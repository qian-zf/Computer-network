#ifndef UTILS_H
#define UTILS_H

#include "Protocol.h"
#include <string>
#include <iostream>
#include <chrono>

// 计算校验和
// 算法：将数据看作16位整数序列求和，回卷溢出位，最后取反
uint16_t calculateChecksum(Packet* pkt);

// 日志记录
// 输出带时间戳的日志信息
void log(const std::string& message);

// 记录数据包信息
// 输出包的 Seq, Ack, Length, Flags 等详细信息
void logPacket(const std::string& action, const Header& header);

// 获取当前时间戳 (毫秒)
uint64_t getCurrentTimeMillis();

// 模拟丢包
// 根据给定的概率 dropProbability 决定是否丢弃当前包
bool shouldDrop(double dropProbability);

#endif
