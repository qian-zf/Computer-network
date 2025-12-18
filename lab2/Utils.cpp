#include "Utils.h"
#include <cstring>
#include <iomanip>

// 计算校验和
uint16_t calculateChecksum(Packet* pkt) {
    // 保存当前的校验和字段，计算时需将其置为0
    uint16_t oldChecksum = pkt->header.checksum;
    pkt->header.checksum = 0;

    uint32_t sum = 0;
    uint16_t* ptr = (uint16_t*)pkt;
    int size = sizeof(Header) + pkt->header.length;

    // 对所有16位字进行求和
    while (size > 1) {
        sum += *ptr++;
        size -= 2;
    }

    // 如果有剩余的1个字节，补齐后加入求和
    if (size > 0) {
        sum += *(uint8_t*)ptr;
    }

    // 将32位和的高16位与低16位相加（回卷）
    while (sum >> 16) {
        sum = (sum & 0xFFFF) + (sum >> 16);
    }

    // 恢复原来的校验和字段
    pkt->header.checksum = oldChecksum;

    // 取反得到最终校验和
    return (uint16_t)~sum;
}

// 打印日志信息
// 输出格式: [时间戳] 消息内容
void log(const std::string& message) {
    std::cout << "[" << getCurrentTimeMillis() << "] " << message << std::endl;
}

// 打印数据包详细信息
void logPacket(const std::string& action, const Header& header) {
    std::cout << "[" << getCurrentTimeMillis() << "] " << action 
              << " Seq=" << header.seq 
              << " Ack=" << header.ack 
              << " Len=" << header.length
              << " Flags=";
    if (header.flags & FLAG_SYN) std::cout << "SYN ";
    if (header.flags & FLAG_ACK) std::cout << "ACK ";
    if (header.flags & FLAG_FIN) std::cout << "FIN ";
    if (header.flags & FLAG_DATA) std::cout << "DATA ";
    std::cout << std::endl;
}

// 获取当前毫秒级时间戳 (自1970年1月1日以来的毫秒数)
uint64_t getCurrentTimeMillis() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

// 模拟丢包
bool shouldDrop(double dropProbability) {
    if (dropProbability <= 0.0) return false;
    // 生成 [0, 1) 之间的随机浮点数，小于 dropProbability 则判定为丢包
    return ((double)rand() / (RAND_MAX)) < dropProbability;
}
