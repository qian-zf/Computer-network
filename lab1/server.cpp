#define WIN32_LEAN_AND_MEAN 
#define _WINSOCK_DEPRECATED_NO_WARNINGS
#include <winsock2.h>
#include <windows.h>
#include <process.h>
#include <stdio.h>
#include <string.h>

#pragma comment(lib, "ws2_32.lib")

#define LISTEN_PORT   8080
#define MAX_USER      10
#define BUF_LEN       1024

SOCKET g_listenSock;                //服务器监听socket
SOCKET g_clientSock[MAX_USER];      //客户端socket数组
char   g_clientName[MAX_USER][32];  //客户端名称数组
int    g_online = 0;                //当前在线人数
CRITICAL_SECTION g_lock;            //保护全局共享数据的临界区，防止多线程同时修改全局变量导致竞争条件

//初始化winsock2.2
void init(void) {
    WSADATA d;
    WSAStartup(MAKEWORD(2, 2), &d);
    InitializeCriticalSection(&g_lock);
}

void get_current_time(char* time_str, int size) {
    SYSTEMTIME st;
    GetLocalTime(&st);
    snprintf(time_str, size, "[%02d:%02d:%02d]", st.wHour, st.wMinute, st.wSecond);
}

void cleanup(void) {
    int i;
    for (i = 0; i < MAX_USER; ++i)
        if (g_clientSock[i] != INVALID_SOCKET)
            closesocket(g_clientSock[i]);
    closesocket(g_listenSock);
    DeleteCriticalSection(&g_lock);
    WSACleanup();
}

//线程函数，实现多线程处理客户端消息收发
unsigned __stdcall ClientThread(void* arg) {
    int idx = *(int*)arg;
    SOCKET s = g_clientSock[idx];
    char buf[BUF_LEN];          // 接收客户端消息的缓冲区
    char msg[BUF_LEN + 64];

    while (1) {
        int n = recv(s, buf, BUF_LEN - 1, 0);
        if (n <= 0) break;  // 客户端断开
        buf[n] = 0;         // 字符串结束符
 
        //消息格式化消息
        char time_str[32];
        get_current_time(time_str, sizeof(time_str));
        snprintf(msg, sizeof(msg), "%s %s: %s\n", time_str, g_clientName[idx], buf);

        // 在服务器端显示消息
        printf("%s", msg);

        //保证同时只有一个线程在修改共享资源或发送消息
        EnterCriticalSection(&g_lock);
        for (int j = 0; j < MAX_USER; ++j)
            if (g_clientSock[j] != INVALID_SOCKET && j != idx)
                send(g_clientSock[j], msg, (int)strlen(msg), 0);
        LeaveCriticalSection(&g_lock);
    }

    // 客户端退出
    EnterCriticalSection(&g_lock);
    printf(">>> %s 离开\n", g_clientName[idx]);
    closesocket(g_clientSock[idx]);
    g_clientSock[idx] = INVALID_SOCKET;
    g_online--;

    char tmp[BUF_LEN];
    sprintf(tmp, ">>> 系统提示：%s 离开当前聊天室\n", g_clientName[idx]);
    for (int j = 0; j < MAX_USER; ++j)
        if (g_clientSock[j] != INVALID_SOCKET)
            send(g_clientSock[j], tmp, (int)strlen(tmp), 0);
    LeaveCriticalSection(&g_lock);

    return 0;
}


int main(void) {
    init();
    for (int i = 0; i < MAX_USER; ++i)
        g_clientSock[i] = INVALID_SOCKET;// 初始化客户端socket数组

    g_listenSock = socket(AF_INET, SOCK_STREAM, 0);//使用IPV4协议，TCP连接，默认协议
    
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;//监听本地所有网卡
    addr.sin_port = htons(LISTEN_PORT);//将端口号转换成网络字节序

    bind(g_listenSock, (struct sockaddr*)&addr, sizeof(addr));
    listen(g_listenSock, MAX_USER);//开始监听
    printf(">>> 服务已启动，端口 %d\n", LISTEN_PORT);

    while (1) {
        struct sockaddr_in caddr;//存储客户端IP和端口信息
        int clen = sizeof(caddr);
        //接受客户端连接
        SOCKET s = accept(g_listenSock, (struct sockaddr*)&caddr, &clen);

        EnterCriticalSection(&g_lock);
        int idx = -1;
        for (int i = 0; i < MAX_USER; ++i)
            if (g_clientSock[i] == INVALID_SOCKET) { idx = i; break; }

        if (idx == -1) {  // 人满
            closesocket(s);
            LeaveCriticalSection(&g_lock);
            continue;
        }

        // 收昵称
        int n = recv(s, g_clientName[idx], 31, 0);
        g_clientName[idx][n > 0 ? n : 0] = 0;
        g_clientSock[idx] = s;
        g_online++;

        printf(">>> %s 进入聊天室\n", g_clientName[idx]);

        char tmp[BUF_LEN];
        sprintf(tmp, ">>> 欢迎 %s, 当前在线 %d\n", g_clientName[idx], g_online);
        send(s, tmp, (int)strlen(tmp), 0);

        sprintf(tmp, ">>> 系统提示：%s 进入聊天室\n", g_clientName[idx]);
        for (int j = 0; j < MAX_USER; ++j)
            if (g_clientSock[j] != INVALID_SOCKET && j != idx)
                send(g_clientSock[j], tmp, (int)strlen(tmp), 0);

        // 创建独立线程处理该客户端
        uintptr_t th = _beginthreadex(NULL, 0, ClientThread, &idx, 0, NULL);
        CloseHandle((HANDLE)th);

        LeaveCriticalSection(&g_lock);
    }

    cleanup();
    return 0;
}
