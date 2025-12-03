// Copyright 2024, Trae AI.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

// Author: Trae AI (traeai@traeai.com)

#include "MessageProtocol.h"
#include "muduo/net/socketsOps.h"
#include <cstring>

using namespace muduo;
using namespace muduo::net;

// 编码文本消息
void MessageProtocol::encodeTextMessage(const TextMessage& msg, Buffer* buf) {
  // 计算消息总长度
  uint32_t total_length = sizeof(MessageHeader) + msg.content.size();
  
  // 准备头部数据
  MessageHeader header = msg.header;
  header.length = hostToNetwork32(total_length);
  header.message_id = hostToNetwork16(header.message_id);
  header.timestamp = hostToNetwork32(header.timestamp);
  header.from_id = hostToNetwork32(header.from_id);
  header.to_id = hostToNetwork32(header.to_id);
  
  // 写入头部
  buf->append(&header, sizeof(MessageHeader));
  
  // 写入消息内容
  buf->append(msg.content.data(), msg.content.size());
}

// 编码流数据
void MessageProtocol::encodeStreamData(const StreamData& data, Buffer* buf) {
  // 计算消息总长度
  uint32_t total_length = sizeof(MessageHeader) + sizeof(uint32_t) + sizeof(uint32_t) + sizeof(bool) + data.data.size();
  
  // 准备头部数据
  MessageHeader header = data.header;
  header.length = hostToNetwork32(total_length);
  header.message_id = hostToNetwork16(header.message_id);
  header.timestamp = hostToNetwork32(header.timestamp);
  header.from_id = hostToNetwork32(header.from_id);
  header.to_id = hostToNetwork32(header.to_id);
  
  // 写入头部
  buf->append(&header, sizeof(MessageHeader));
  
  // 写入流ID
  uint32_t stream_id = hostToNetwork32(data.stream_id);
  buf->append(&stream_id, sizeof(uint32_t));
  
  // 写入序列码
  uint32_t sequence = hostToNetwork32(data.sequence);
  buf->append(&sequence, sizeof(uint32_t));
  
  // 写入is_last标志
  buf->append(&data.is_last, sizeof(bool));
  
  // 写入流数据
  buf->append(data.data.data(), data.data.size());
}

// 编码流确认
void MessageProtocol::encodeStreamAck(const StreamAck& ack, Buffer* buf) {
  // 计算消息总长度
  uint32_t total_length = sizeof(MessageHeader) + sizeof(uint32_t) + sizeof(uint32_t) + sizeof(bool);
  
  // 准备头部数据
  MessageHeader header = ack.header;
  header.length = hostToNetwork32(total_length);
  header.message_id = hostToNetwork16(header.message_id);
  header.timestamp = hostToNetwork32(header.timestamp);
  header.from_id = hostToNetwork32(header.from_id);
  header.to_id = hostToNetwork32(header.to_id);
  
  // 写入头部
  buf->append(&header, sizeof(MessageHeader));
  
  // 写入流ID
  uint32_t stream_id = hostToNetwork32(ack.stream_id);
  buf->append(&stream_id, sizeof(uint32_t));
  
  // 写入序列码
  uint32_t sequence = hostToNetwork32(ack.sequence);
  buf->append(&sequence, sizeof(uint32_t));
  
  // 写入is_success标志
  buf->append(&ack.is_success, sizeof(bool));
}

// 解码消息头部
bool MessageProtocol::decodeHeader(Buffer* buf, MessageHeader* header) {
  if (buf->readableBytes() < sizeof(MessageHeader)) {
    return false;
  }
  
  // 读取头部数据
  const char* data = buf->peek();
  std::memcpy(header, data, sizeof(MessageHeader));
  
  // 转换为主机字节序
  header->length = networkToHost32(header->length);
  header->message_id = networkToHost16(header->message_id);
  header->timestamp = networkToHost32(header->timestamp);
  header->from_id = networkToHost32(header->from_id);
  header->to_id = networkToHost32(header->to_id);
  
  // 检查消息长度是否合理
  if (header->length < sizeof(MessageHeader) || header->length > 1024 * 1024) {
    // 消息长度不合理，可能是协议错误
    return false;
  }
  
  return true;
}

// 解码文本消息
bool MessageProtocol::decodeTextMessage(Buffer* buf, const MessageHeader& header, TextMessage* msg) {
  if (buf->readableBytes() < header.length) {
    return false;
  }
  
  // 设置消息头部
  msg->header = header;
  
  // 计算消息内容长度
  size_t content_length = header.length - sizeof(MessageHeader);
  
  // 读取消息内容
  msg->content.assign(buf->peek() + sizeof(MessageHeader), content_length);
  
  // 移动读指针
  buf->retrieve(header.length);
  
  return true;
}

// 解码流数据
bool MessageProtocol::decodeStreamData(Buffer* buf, const MessageHeader& header, StreamData* data) {
  if (buf->readableBytes() < header.length) {
    return false;
  }
  
  // 设置消息头部
  data->header = header;
  
  // 计算数据部分长度
  size_t data_part_length = header.length - sizeof(MessageHeader);
  
  // 检查数据部分长度是否合理
  if (data_part_length < sizeof(uint32_t) + sizeof(uint32_t) + sizeof(bool)) {
    return false;
  }
  
  // 读取流ID
  const char* stream_data = buf->peek() + sizeof(MessageHeader);
  uint32_t stream_id;
  std::memcpy(&stream_id, stream_data, sizeof(uint32_t));
  data->stream_id = networkToHost32(stream_id);
  
  // 读取序列码
  uint32_t sequence;
  std::memcpy(&sequence, stream_data + sizeof(uint32_t), sizeof(uint32_t));
  data->sequence = networkToHost32(sequence);
  
  // 读取is_last标志
  std::memcpy(&data->is_last, stream_data + sizeof(uint32_t) + sizeof(uint32_t), sizeof(bool));
  
  // 读取流数据
  size_t data_length = data_part_length - (sizeof(uint32_t) + sizeof(uint32_t) + sizeof(bool));
  data->data.assign(stream_data + sizeof(uint32_t) + sizeof(uint32_t) + sizeof(bool), data_length);
  
  // 移动读指针
  buf->retrieve(header.length);
  
  return true;
}

// 解码流确认
bool MessageProtocol::decodeStreamAck(Buffer* buf, const MessageHeader& header, StreamAck* ack) {
  if (buf->readableBytes() < header.length) {
    return false;
  }
  
  // 设置消息头部
  ack->header = header;
  
  // 计算数据部分长度
  size_t data_part_length = header.length - sizeof(MessageHeader);
  
  // 检查数据部分长度是否合理
  if (data_part_length < sizeof(uint32_t) + sizeof(uint32_t) + sizeof(bool)) {
    return false;
  }
  
  // 读取流ID
  const char* ack_data = buf->peek() + sizeof(MessageHeader);
  uint32_t stream_id;
  std::memcpy(&stream_id, ack_data, sizeof(uint32_t));
  ack->stream_id = networkToHost32(stream_id);
  
  // 读取序列码
  uint32_t sequence;
  std::memcpy(&sequence, ack_data + sizeof(uint32_t), sizeof(uint32_t));
  ack->sequence = networkToHost32(sequence);
  
  // 读取is_success标志
  std::memcpy(&ack->is_success, ack_data + sizeof(uint32_t) + sizeof(uint32_t), sizeof(bool));
  
  // 移动读指针
  buf->retrieve(header.length);
  
  return true;
}
