#include "Protocol.h"
#include "Utils.h"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iostream>
#include <fstream>
#include <vector>
#include <thread>
#include <mutex>
#include <algorithm>
#include <cmath>

#pragma comment(lib, "ws2_32.lib")

#define RECV_IP "127.0.0.1"
#define RECV_PORT 9876

// 全局配置变量
int g_maxWindowSize = 20; // 接收方通告的最大窗口大小 (流控)
double g_lossRate = 0.0;  // 模拟丢包率

SOCKET sockfd;
sockaddr_in serverAddr;
int addrLen = sizeof(serverAddr);

// 数据缓冲区
std::vector<Packet> allPackets; // 存储所有待发送的数据包
std::vector<bool> isAcked;      // 标记每个包是否已收到ACK
std::vector<uint64_t> sentTime; // 记录每个包的发送时间，用于计算RTO

// 拥塞控制与滑动窗口状态变量
uint32_t base = 0;           // 发送窗口基序号 (最早未确认的包的序号)
uint32_t nextSeqNum = 0;     // 下一个待发送的包的序号
double cwnd = 1.0;           // 拥塞窗口大小 (Congestion Window)
int ssthresh = 16;           // 慢启动阈值 (Slow Start Threshold)
int dupAckCount = 0;         // 重复ACK计数 (用于快速重传)
bool isFastRecovery = false; // 是否处于快速恢复阶段

std::mutex mtx;              // 互斥锁，保护共享变量
bool transferComplete = false; // 传输是否完成标志
bool receiverRunning = true;   // 接收线程运行标志

// 统计信息
uint64_t startTimeVal;
uint64_t endTimeVal;

// 发送数据包函数
void sendPacket(Packet& pkt) {
    // 模拟数据包丢失 (仅针对DATA包)
    if (pkt.header.flags & FLAG_DATA && shouldDrop(g_lossRate)) {
        log("SIMULATED LOSS: Dropped packet seq=" + std::to_string(pkt.header.seq));
        return;
    }
    // 计算校验和并发送
    pkt.header.checksum = calculateChecksum(&pkt);
    sendto(sockfd, (char*)&pkt, sizeof(Header) + pkt.header.length, 0, (sockaddr*)&serverAddr, addrLen);
    logPacket("Sent", pkt.header);
}

// 接收ACK线程函数
void receiveThreadFunc() {
    Packet pkt;
    sockaddr_in fromAddr;
    int fromLen = sizeof(fromAddr);

    while (receiverRunning) {
        // 接收ACK，非阻塞模式或带超时
        int bytes = recvfrom(sockfd, (char*)&pkt, sizeof(Packet), 0, (sockaddr*)&fromAddr, &fromLen);
        if (bytes <= 0) continue; // 超时或错误，继续循环

        // 校验和检查
        if (calculateChecksum(&pkt) != pkt.header.checksum) {
            log("Checksum failed for ACK");
            continue;
        }

        logPacket("Received", pkt.header);

        if (pkt.header.flags & FLAG_ACK) {
            std::lock_guard<std::mutex> lock(mtx);
            uint32_t ack = pkt.header.ack;

            // 处理数据包的ACK (Seq对应allPackets的下标)
            
            if (ack >= allPackets.size()) continue; // 越界检查

            if (isAcked[ack]) {
                // 如果收到乱序的ACK (ack > base)，视为拥塞信号
                continue; 
            }

            // 标记为已确认
            isAcked[ack] = true;

            if (ack == base) {
                // 收到基序号的ACK，窗口右移
                while (base < allPackets.size() && isAcked[base]) {
                    base++;
                }

                // RENO算法: 收到新数据的ACK
                dupAckCount = 0;
                if (isFastRecovery) {
                    // 退出快速恢复
                    isFastRecovery = false;
                    cwnd = ssthresh; 
                } else {
                    // 慢启动或拥塞避免
                    if (cwnd < ssthresh) {
                        cwnd += 1.0; // 慢启动: 指数增长
                    } else {
                        cwnd += 1.0 / cwnd; // 拥塞避免: 线性增长
                    }
                }
            } else if (ack > base) {
                // 收到乱序ACK (Gap detected)
                // 视为重复ACK，增加计数
                dupAckCount++;
                if (dupAckCount == 3) {
                    // 触发快速重传 (Fast Retransmit)
                    log("触发快重传 seq=" + std::to_string(base));
                    ssthresh = (std::max)(2, (int)cwnd / 2);
                    cwnd = ssthresh + 3;
                    isFastRecovery = true;
                    
                    // 立即重传丢失的基序号包
                    if (base < allPackets.size()) {
                        sendPacket(allPackets[base]);
                        sentTime[base] = getCurrentTimeMillis();
                    }
                }
            }
        }
        
        // 检查是否所有包都已确认
        if (base >= allPackets.size()) {
            transferComplete = true;
        }
    }
}

int main(int argc, char* argv[]) {
    srand(time(NULL));
    // 初始化 Winsock
    WSADATA wsaData;
    WSAStartup(MAKEWORD(2, 2), &wsaData);

    // 创建UDP套接字
    sockfd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    
    // 设置接收超时，避免线程永久阻塞
    DWORD timeout = 100; // 100ms
    setsockopt(sockfd, SOL_SOCKET, SO_RCVTIMEO, (const char*)&timeout, sizeof(timeout));

    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(RECV_PORT);
    inet_pton(AF_INET, RECV_IP, &serverAddr.sin_addr);

    // 设置控制台输出为UTF-8 (已注释，避免乱码)
    // SetConsoleOutputCP(65001);

    // 读取文件配置
    std::string filename = "test_file.txt";
    if (argc > 1) filename = argv[1];
    if (argc > 2) g_maxWindowSize = std::stoi(argv[2]);
    if (argc > 3) g_lossRate = std::stod(argv[3]);

    std::cout << "配置: 窗口大小=" << g_maxWindowSize << ", 丢包率=" << g_lossRate << std::endl;
    
    std::ifstream file(filename, std::ios::binary);
    if (!file) {
        std::cerr << "无法打开文件 " << filename << std::endl;
        return 1;
    }

    // 将文件分片打包
    int seq = 0; 
    while (!file.eof()) {
        Packet pkt;
        memset(&pkt, 0, sizeof(pkt));
        file.read(pkt.data, MSS);
        pkt.header.length = (uint16_t)file.gcount();
        if (pkt.header.length == 0) break;
        
        pkt.header.seq = seq++;
        pkt.header.flags = FLAG_DATA;
        allPackets.push_back(pkt);
        isAcked.push_back(false);
        sentTime.push_back(0);
    }
    file.close();

    log("已加载 " + std::to_string(allPackets.size()) + " 个数据包，来自文件: " + filename);

    // --- 三次握手 ---
    log("开始握手...");
    // 1. 发送 SYN
    Packet synPkt;
    memset(&synPkt, 0, sizeof(synPkt));
    synPkt.header.flags = FLAG_SYN;
    synPkt.header.seq = 0; // 初始序列号 (ISN)
    sendPacket(synPkt);

    // 2. 等待 SYN-ACK
    Packet rxPkt;
    bool connected = false;
    while (!connected) {
        int bytes = recvfrom(sockfd, (char*)&rxPkt, sizeof(rxPkt), 0, (sockaddr*)&serverAddr, &addrLen);
        if (bytes > 0) {
            if (rxPkt.header.flags & (FLAG_SYN | FLAG_ACK)) {
                log("收到 SYN-ACK");
                connected = true;
            }
        } else {
            // 超时重传 SYN
            log("等待 SYN-ACK 超时，重试中...");
            sendPacket(synPkt);
        }
    }

    // 3. 发送 ACK
    Packet ackPkt;
    memset(&ackPkt, 0, sizeof(ackPkt));
    ackPkt.header.flags = FLAG_ACK;
    ackPkt.header.ack = rxPkt.header.seq + 1;
    sendPacket(ackPkt);
    log("握手完成，开始传输数据。");

    startTimeVal = getCurrentTimeMillis();

    // 启动接收线程处理ACK
    std::thread rxThread(receiveThreadFunc);

    bool finished = false;

    // --- 主发送循环 ---
    while (!finished) {
        {
            std::lock_guard<std::mutex> lock(mtx);
            if (transferComplete) {
                finished = true;
                break;
            }

            // 计算有效发送窗口: min(拥塞窗口, 接收方窗口)
            int effectiveWindow = (std::min)((int)cwnd, g_maxWindowSize); 
            
            // 发送窗口内的未发送数据包
            while (nextSeqNum < allPackets.size() && nextSeqNum < base + effectiveWindow) {
                if (sentTime[nextSeqNum] == 0) { // 如果尚未发送
                    sendPacket(allPackets[nextSeqNum]);
                    sentTime[nextSeqNum] = getCurrentTimeMillis();
                }
                nextSeqNum++;
            }

            // 检查超时
            uint64_t now = getCurrentTimeMillis();
            for (uint32_t i = base; i < nextSeqNum; ++i) {
                if (!isAcked[i] && (now - sentTime[i] > TIMEOUT_MS)) {
                    log("超时重传 seq=" + std::to_string(i));
                    
                    // RENO 超时逻辑
                    ssthresh = (std::max)(2, (int)cwnd / 2);
                    cwnd = 1.0;          // 拥塞窗口重置为1
                    dupAckCount = 0;
                    isFastRecovery = false;

                    // 重传超时包
                    sendPacket(allPackets[i]);
                    sentTime[i] = now;
                    
                    // 每次循环仅处理一个超时事件，避免过度反应
                    break; 
                }
            }
        }
        // 避免CPU占用过高
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    endTimeVal = getCurrentTimeMillis();
    receiverRunning = false;
    rxThread.join();

    // --- 断开连接 (挥手) ---
    log("数据传输完成，开始断开连接...");
    Packet finPkt;
    memset(&finPkt, 0, sizeof(finPkt));
    finPkt.header.flags = FLAG_FIN;
    finPkt.header.seq = allPackets.size(); // 序列号为最后一个数据包之后
    sendPacket(finPkt);

    bool closed = false;
    while (!closed) {
        int bytes = recvfrom(sockfd, (char*)&rxPkt, sizeof(rxPkt), 0, (sockaddr*)&serverAddr, &addrLen);
        if (bytes > 0) {
            if (rxPkt.header.flags & FLAG_ACK) { // 收到 FIN-ACK
                log("收到 FIN-ACK");
                closed = true;
            }
        } else {
            log("等待 FIN-ACK 超时，重试中...");
            sendPacket(finPkt);
        }
    }

    // 计算统计数据
    double durationSeconds = (double)(endTimeVal - startTimeVal) / 1000.0;
    double totalBytes = allPackets.size() * MSS; // 近似总字节数
    double throughput = (totalBytes * 8) / durationSeconds / 1000000.0; // Mbps

    std::cout << "传输时间: " << durationSeconds << " s" << std::endl;
    std::cout << "平均吞吐率: " << throughput << " Mbps" << std::endl;

    closesocket(sockfd);
    WSACleanup();
    return 0;
}
