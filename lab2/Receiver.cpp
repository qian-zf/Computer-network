#define NOMINMAX
#include "Protocol.h"
#include "Utils.h"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iostream>
#include <fstream>
#include <map>
#include <string>

#pragma comment(lib, "ws2_32.lib")

#define RECV_PORT 9876

// 全局变量
int g_maxWindowSize = 20; // 接收窗口大小
double g_lossRate = 0.0;  // 模拟ACK丢包率

SOCKET sockfd;                // 套接字描述符
sockaddr_in clientAddr;       // 客户端地址信息结构体
int addrLen = sizeof(clientAddr); // 地址结构体长度

uint32_t expectedSeq = 0; // 期望接收的下一个序列号 (用于按序写入文件)
std::map<uint32_t, Packet> packetBuffer; // 乱序包缓冲区 (Buffer for out-of-order packets)
std::ofstream outFile;    // 输出文件流
bool isConnected = false; // 连接状态

// 发送控制包 (ACK/SYN/FIN)
void sendControlPacket(uint32_t ackNum, uint16_t flags) {
    Packet pkt;
    memset(&pkt, 0, sizeof(pkt));
    pkt.header.seq = 0; // 控制包序列号通常不重要，或者单独维护
    pkt.header.ack = ackNum;
    pkt.header.flags = flags;
    pkt.header.recv_window = g_maxWindowSize; // 通告接收窗口大小
    pkt.header.length = 0;
    pkt.header.checksum = calculateChecksum(&pkt);
    
    // 模拟ACK丢失 (仅用于测试)
    if (shouldDrop(g_lossRate)) {
        log("模拟丢包: 丢弃ACK ack=" + std::to_string(ackNum));
        return;
    }

    // 将构建好的控制包发送给发送端
    // 参数说明: sockfd=套接字, pkt=数据包, sizeof(Header)=仅发送头部(控制包无数据), 0=标志位, clientAddr=目标地址
    sendto(sockfd, (char*)&pkt, sizeof(Header), 0, (sockaddr*)&clientAddr, addrLen);
    
    // 记录发送的数据包信息到控制台日志
    logPacket("Sent", pkt.header);
}

int main(int argc, char* argv[]) {
    // 初始化 Winsock
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        std::cerr << "WSAStartup failed" << std::endl;
        return 1;
    }

    // 创建 socket
    sockfd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sockfd == INVALID_SOCKET) {
        std::cerr << "Socket creation failed" << std::endl;
        WSACleanup();
        return 1;
    }

    // 绑定端口
    sockaddr_in serverAddr;
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_addr.s_addr = INADDR_ANY;
    serverAddr.sin_port = htons(RECV_PORT);

    if (bind(sockfd, (sockaddr*)&serverAddr, sizeof(serverAddr)) == SOCKET_ERROR) {
        std::cerr << "Bind failed" << std::endl;
        closesocket(sockfd);
        WSACleanup();
        return 1;
    }


    // 解析命令行参数
    std::string filename = "received_file.txt";
    if (argc > 1) filename = argv[1];
    if (argc > 2) g_lossRate = std::stod(argv[2]);
    if (argc > 3) g_maxWindowSize = std::stoi(argv[3]);

    std::cout << "配置: 丢包率=" << g_lossRate << ", 窗口大小=" << g_maxWindowSize << std::endl;
    
    log("接收端已启动，端口号: " + std::to_string(RECV_PORT));

    Packet pkt;
    while (true) {
        // 接收数据包
        // 阻塞等待从发送端接收数据，存储到pkt结构体中
        int bytesReceived = recvfrom(sockfd, (char*)&pkt, sizeof(Packet), 0, (sockaddr*)&clientAddr, &addrLen);
        if (bytesReceived <= 0) continue;

        // 校验和验证
        // 计算接收到的包的校验和，与包头中的校验和进行对比，确保数据未损坏
        uint16_t receivedChecksum = pkt.header.checksum;
        if (calculateChecksum(&pkt) != receivedChecksum) {
            log("校验和失败，丢弃包 seq=" + std::to_string(pkt.header.seq));
            continue;
        }

        // logPacket("Received", pkt.header); // 减少日志输出以提高性能，或按需开启

        // 处理握手: SYN
        if (pkt.header.flags & FLAG_SYN) {
            log("收到 SYN");
            expectedSeq = pkt.header.seq + 1; // 假设SYN占用1个序列号，实际上数据包seq从0开始
            // 这里为了简单，我们重置状态
            expectedSeq = 0; 
            packetBuffer.clear();
            
            // 打开文件准备写入
            if (outFile.is_open()) outFile.close();
            outFile.open(filename, std::ios::binary);
            
            isConnected = true;
            
            // 回复 SYN-ACK
            // 这里的Seq其实应该是随机的，Ack是对方Seq+1
            // 我们的简化协议中，SYN包Seq=0，我们回复Ack=1 (如果认为SYN占1位)
            // 或者Ack=0表示期待Seq=0的数据
            // Sender.cpp中: SYN seq=0. Expected data starts at seq=0.
            // 所以我们回复 ACK 0 或者 ACK 1?
            sendControlPacket(0, FLAG_SYN | FLAG_ACK);
            continue;
        }

        // 处理断开: FIN
        if (pkt.header.flags & FLAG_FIN) {
            log("收到 FIN");
            // 回复 FIN-ACK
            sendControlPacket(pkt.header.seq + 1, FLAG_ACK | FLAG_FIN);
            
            if (outFile.is_open()) outFile.close();
            isConnected = false;
            log("文件传输完成。已保存至 " + filename);
            
            // 稍微等待一下以确保ACK发送出去，或者直接退出
            // 实验室环境通常可以直接退出，或者等待下一个连接
            break;
        }

        // 如果连接尚未建立（即没有收到过SYN包），则忽略所有数据包
        // 这防止了在握手完成前处理无效的数据传输
        if (!isConnected) continue;

        // --- 数据处理 ---
        
        // 收到任何有效数据包，都发送ACK (累计确认或选择性确认)
        // 本实现采用类似SR的方式，对收到的每个包回复ACK
        sendControlPacket(pkt.header.seq, FLAG_ACK);

        if (pkt.header.length > 0) {
            // 如果是按序到达的包
            if (pkt.header.seq == expectedSeq) {
                // 写入文件
                outFile.write(pkt.data, pkt.header.length);
                expectedSeq++;

                // 检查缓冲区中是否有后续连续的包
                while (packetBuffer.count(expectedSeq)) {
                    Packet& p = packetBuffer[expectedSeq];
                    outFile.write(p.data, p.header.length);
                    packetBuffer.erase(expectedSeq);
                    expectedSeq++; 
                }
            } else if (pkt.header.seq > expectedSeq) {
                // 乱序到达，存入缓冲区
                if (packetBuffer.find(pkt.header.seq) == packetBuffer.end()) {
                    // 防止重复存入
                    packetBuffer[pkt.header.seq] = pkt;
                }
            }
            // 如果 seq < expectedSeq，说明是重复包，已经处理过，直接忽略(前面已经发了ACK)
        }
    }

    closesocket(sockfd);
    WSACleanup();
    return 0;
}
