#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <cstdint>

// 标志位定义
const uint16_t FLAG_SYN = 0x01;  // 同步标志，用于建立连接
const uint16_t FLAG_ACK = 0x02;  // 确认标志，用于确认收到数据
const uint16_t FLAG_FIN = 0x04;  // 结束标志，用于断开连接
const uint16_t FLAG_DATA = 0x08; // 数据标志，表示包含有效载荷

// 常量定义
const int MSS = 1024;            // 最大分段大小 (Maximum Segment Size)
// const int MAX_WINDOW_SIZE = 20; // 窗口大小现在作为全局变量在cpp文件中定义，以便运行时配置
const int TIMEOUT_MS = 5;      // 超时时间 (毫秒)

// 确保结构体按1字节对齐，避免编译器自动填充导致网络传输格式不一致
#pragma pack(push, 1)

// 数据包头部结构
struct Header {
    uint32_t seq;           // 序列号
    uint32_t ack;           // 确认号
    uint16_t flags;         // 标志位 (SYN, ACK, FIN, DATA)
    uint16_t recv_window;   // 接收窗口大小 (用于流量控制)
    uint16_t checksum;      // 校验和 (用于错误检测)
    uint16_t length;        // 数据部分长度
};
#pragma pack(pop)

// 完整数据包结构
struct Packet {
    Header header;          // 头部
    char data[MSS];         // 数据载荷
};

#endif
