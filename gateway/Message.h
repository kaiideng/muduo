// Copyright 2023, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#ifndef GATEWAY_MESSAGE_H
#define GATEWAY_MESSAGE_H

#include <muduo/base/Types.h>
#include <muduo/net/Buffer.h>
#include <cstdint>
#include <vector>
#include <string>

namespace gateway
{

// 消息类型枚举
enum class MessageType : uint8_t
{
    kRegisterUser = 0,        // 用户注册
    kUnregisterUser,          // 用户注销
    kUserMessage,             // 用户消息
    kGroupMessage,            // 群组消息
    kFragment,                // 消息分片
    kFragmentAck,             // 分片确认
    kClusterRoute,            // 集群路由消息
    kHeartbeat,               // 心跳消息
    kAck,                     // 通用确认
    kError                    // 错误消息
};

// 消息头结构
struct MessageHeader
{
    uint32_t magic;            // 魔术字，用于验证消息完整性
    uint32_t length;           // 消息总长度（包括头部和负载）
    MessageType type;          // 消息类型
    int64_t messageId;         // 消息ID，全局唯一
    int64_t timestamp;         // 消息时间戳
    uint16_t checksum;         // 校验和

    MessageHeader() : magic(0x12345678), length(0), type(MessageType::kUserMessage),
                      messageId(0), timestamp(0), checksum(0) {}
};

// 消息分片结构
struct MessageFragment
{
    int64_t messageId;         // 所属消息ID
    int fragmentIndex;         // 分片索引
    int totalFragments;        // 总分片数
    int fragmentSize;          // 本分片大小
    std::string data;          // 分片数据

    MessageFragment() : messageId(0), fragmentIndex(0), totalFragments(0), fragmentSize(0) {}
};

// 消息类
class Message
{
private:
    MessageHeader header_;
    std::string payload_;

public:
    Message() = default;
    explicit Message(MessageType type) { header_.type = type; }

    // 获取消息头
    const MessageHeader& header() const { return header_; }
    MessageHeader& header() { return header_; }

    // 获取负载
    const std::string& payload() const { return payload_; }
    std::string& payload() { return payload_; }

    // 设置负载
    void setPayload(const std::string& payload) { payload_ = payload; }
    void setPayload(std::string&& payload) { payload_ = std::move(payload); }

    // 序列化消息到Buffer
    void serialize(muduo::net::Buffer* buf) const;

    // 从Buffer反序列化消息
    static Message deserialize(muduo::net::Buffer* buf);

    // 计算校验和
    static uint16_t calculateChecksum(const char* data, size_t length);

    // 验证消息完整性
    bool isValid() const;
};

// 消息序列化和反序列化函数
void serializeFragment(const MessageFragment& fragment, std::string* data);
MessageFragment deserializeFragment(const std::string& data);

// 常量定义
const size_t kMaxMessageSize = 1024 * 1024;  // 最大消息大小（1MB）
const size_t kFragmentSize = 1024 * 64;      // 分片大小（64KB）
const int kMaxRetransmitTimes = 3;           // 最大重传次数
const int kFragmentTimeout = 1000;           // 分片超时时间（毫秒）

} // namespace gateway

#endif // GATEWAY_MESSAGE_H
