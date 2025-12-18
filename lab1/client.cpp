#define _CRT_SECURE_NO_WARNINGS
#define _WINSOCK_DEPRECATED_NO_WARNINGS
#define WIN32_LEAN_AND_MEAN

#include <winsock2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <process.h>
#include <locale.h>
#pragma comment(lib, "ws2_32.lib")

#define BUFFER_SIZE 1024                // 缓冲区大小
#define PORT 8080                      // 服务器端口号


// 接收数据线程函数
unsigned __stdcall ReceiveThread(void* socket_ptr) {
    SOCKET client_socket = *(SOCKET*)socket_ptr;
    char buffer[BUFFER_SIZE];

    while (1) {
        int bytes_received = recv(client_socket, buffer, sizeof(buffer) - 1, 0);

        if (bytes_received > 0) {                       // 接收到数据
            buffer[bytes_received] = '\0';
            printf("%s", buffer);                       // 打印信息
            fflush(stdout);
        }
        else if (bytes_received == 0) {                 // 连接被关闭
            printf("\n连接已关闭\n");
            break;
        }
        else {                                          // 接收数据出错
            int error = WSAGetLastError();
            if (error == WSAECONNRESET) {               // 连接被重置
                printf("\n连接被重置\n");
                break;
            }
            else if (error != WSAEWOULDBLOCK) {         // 非阻塞模式下的错误
                printf("\n接收错误: %d\n", error);
                break;
            }
        }

        Sleep(100);     // 线程休眠 100ms 以减少 CPU 占用
    }
    return 0;
}


int main() {
    //控制台初始化
    SetConsoleOutputCP(936);
    SetConsoleCP(936);
    setlocale(LC_ALL, "chs");

    // Winsock 初始化
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        printf("WSAStartup 初始化失败\n");
        return 1;
    }

    SOCKET client_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (client_socket == INVALID_SOCKET) {
        printf("创建 socket 失败: %d\n", WSAGetLastError());
        WSACleanup();
        return 1;
    }

    struct sockaddr_in server_addr;
    char buffer[BUFFER_SIZE];
    char username[50];
    HANDLE receive_thread;

    //获取用户名
    while (1) {
        printf("请输入用户名: ");
        fflush(stdout);

        //读取输入逻辑整合
        if (fgets(username, sizeof(username), stdin) == NULL) continue;
        int len = (int)strlen(username);
        if (len > 0 && username[len - 1] == '\n') {
            username[len - 1] = '\0';
            len--;
        }
        if (len > 0) break;  // 非空用户名，退出循环
        printf("用户名不能为空，请重新输入。\n");
    }

    printf("正在连接到服务器...\n");

    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(PORT);
    server_addr.sin_addr.s_addr = inet_addr("127.0.0.1");

    if (connect(client_socket, (struct sockaddr*)&server_addr, sizeof(server_addr)) == SOCKET_ERROR) {
        printf("连接失败: %d\n请确保服务器正在运行\n", WSAGetLastError());
        closesocket(client_socket);
        WSACleanup();
        return 1;
    }

    send(client_socket, username, (int)strlen(username), 0);

    // 设置非阻塞模式
    u_long mode = 1;
    ioctlsocket(client_socket, FIONBIO, &mode);

    receive_thread = (HANDLE)_beginthreadex(NULL, 0, ReceiveThread, &client_socket, 0, NULL);
    if (receive_thread == NULL) {
        printf("创建接收线程失败\n");
        closesocket(client_socket);
        WSACleanup();
        return 1;
    }

    printf("接收线程创建成功\n");
    printf("请输入消息并按回车键发送，输入 'quit' 退出\n\n");

    //循环发送消息
    while (1) {
        fflush(stdout);

        //用户输入整合
        if (fgets(buffer, sizeof(buffer), stdin) == NULL) continue;
        int input_len = (int)strlen(buffer);
        if (input_len > 0 && buffer[input_len - 1] == '\n') {
            buffer[input_len - 1] = '\0';
            input_len--;
        }
        if (input_len == 0) continue;

        if (strcmp(buffer, "quit") == 0) break;

        if (send(client_socket, buffer, input_len, 0) == SOCKET_ERROR) {
            printf("发送失败: %d\n", WSAGetLastError());
            break;
        }
    }

    //清理资源
    WaitForSingleObject(receive_thread, 2000);
    CloseHandle(receive_thread);
    closesocket(client_socket);
    WSACleanup();

    printf("客户端已退出\n");
    return 0;
}
