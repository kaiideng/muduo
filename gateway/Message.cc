// Copyright 2023, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include "Message.h"
#include <cstring>
#include <algorithm>

namespace gateway
{

void Message::serialize(muduo::net::Buffer* buf) const
{
    // 计算消息总长度
    size_t headerSize = sizeof(MessageHeader);
    size_t payloadSize = payload_.size();
    size_t totalSize = headerSize + payloadSize;

    // 填充消息头
    MessageHeader header = header_;
    header.length = static_cast<uint32_t>(totalSize);
    header.checksum = calculateChecksum(payload_.data(), payload_.size());

    // 将消息头写入Buffer
    buf->append(&header, headerSize);

    // 将负载写入Buffer
    if (payloadSize > 0)
    {
        buf->append(payload_.data(), payloadSize);
    }
}

Message Message::deserialize(muduo::net::Buffer* buf)
{
    Message message;

    // 检查是否有足够的数据
    size_t headerSize = sizeof(MessageHeader);
    if (buf->readableBytes() < headerSize)
    {
        return message;
    }

    // 读取消息头
    MessageHeader header;
    memcpy(&header, buf->peek(), headerSize);

    // 检查魔术字
    if (header.magic != 0x12345678)
    {
        buf->retrieve(headerSize);
        return message;
    }

    // 检查消息长度
    if (buf->readableBytes() < header.length)
    {
        return message;
    }

    // 读取负载
    size_t payloadSize = header.length - headerSize;
    std::string payload;
    if (payloadSize > 0)
    {
        payload.assign(buf->peek() + headerSize, payloadSize);
    }

    // 验证校验和
    uint16_t checksum = calculateChecksum(payload.data(), payload.size());
    if (checksum != header.checksum)
    {
        buf->retrieve(header.length);
        return message;
    }

    // 消息有效，设置到message对象
    message.header_ = header;
    message.payload_ = std::move(payload);

    // 从Buffer中移除已读取的数据
    buf->retrieve(header.length);

    return message;
}

uint16_t Message::calculateChecksum(const char* data, size_t length)
{
    uint32_t sum = 0;
    const uint16_t* ptr = reinterpret_cast<const uint16_t*>(data);
    size_t words = length / 2;

    for (size_t i = 0; i < words; ++i)
    {
        sum += ptr[i];
    }

    // 处理剩余的字节
    if (length % 2 != 0)
    {
        sum += reinterpret_cast<const uint8_t*>(data)[length - 1];
    }

    // 折叠校验和
    while (sum >> 16)
    {
        sum = (sum & 0xFFFF) + (sum >> 16);
    }

    return static_cast<uint16_t>(~sum);
}

bool Message::isValid() const
{
    if (header_.magic != 0x12345678)
    {
        return false;
    }

    size_t headerSize = sizeof(MessageHeader);
    if (header_.length != headerSize + payload_.size())
    {
        return false;
    }

    uint16_t checksum = calculateChecksum(payload_.data(), payload_.size());
    return checksum == header_.checksum;
}

void serializeFragment(const MessageFragment& fragment, std::string* data)
{
    // 序列化分片信息
    size_t messageIdSize = sizeof(fragment.messageId);
    size_t fragmentIndexSize = sizeof(fragment.fragmentIndex);
    size_t totalFragmentsSize = sizeof(fragment.totalFragments);
    size_t fragmentSizeSize = sizeof(fragment.fragmentSize);
    size_t dataSize = fragment.data.size();

    size_t totalSize = messageIdSize + fragmentIndexSize + totalFragmentsSize + fragmentSizeSize + dataSize;
    data->resize(totalSize);

    char* ptr = &(*data)[0];
    memcpy(ptr, &fragment.messageId, messageIdSize);
    ptr += messageIdSize;

    memcpy(ptr, &fragment.fragmentIndex, fragmentIndexSize);
    ptr += fragmentIndexSize;

    memcpy(ptr, &fragment.totalFragments, totalFragmentsSize);
    ptr += totalFragmentsSize;

    memcpy(ptr, &fragment.fragmentSize, fragmentSizeSize);
    ptr += fragmentSizeSize;

    if (dataSize > 0)
    {
        memcpy(ptr, fragment.data.data(), dataSize);
    }
}

MessageFragment deserializeFragment(const std::string& data)
{
    MessageFragment fragment;

    size_t messageIdSize = sizeof(fragment.messageId);
    size_t fragmentIndexSize = sizeof(fragment.fragmentIndex);
    size_t totalFragmentsSize = sizeof(fragment.totalFragments);
    size_t fragmentSizeSize = sizeof(fragment.fragmentSize);

    size_t minSize = messageIdSize + fragmentIndexSize + totalFragmentsSize + fragmentSizeSize;
    if (data.size() < minSize)
    {
        return fragment;
    }

    const char* ptr = data.data();
    memcpy(&fragment.messageId, ptr, messageIdSize);
    ptr += messageIdSize;

    memcpy(&fragment.fragmentIndex, ptr, fragmentIndexSize);
    ptr += fragmentIndexSize;

    memcpy(&fragment.totalFragments, ptr, totalFragmentsSize);
    ptr += totalFragmentsSize;

    memcpy(&fragment.fragmentSize, ptr, fragmentSizeSize);
    ptr += fragmentSizeSize;

    size_t dataSize = data.size() - minSize;
    if (dataSize > 0 && dataSize == fragment.fragmentSize)
    {
        fragment.data.assign(ptr, dataSize);
    }

    return fragment;
}

} // namespace gateway
