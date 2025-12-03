// Copyright 2024, Trae AI.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

// Author: Trae AI (traeai@traeai.com)

#ifndef REALTIME_PROXY_MESSAGE_PROTOCOL_H
#define REALTIME_PROXY_MESSAGE_PROTOCOL_H

#include "muduo/base/Types.h"
#include "muduo/net/Buffer.h"

namespace muduo {
namespace net {

// 消息类型枚举
enum MessageType {
  kTextMessage = 1,
  kAudioStream = 2,
  kVideoStream = 3,
  kStreamAck = 4,
  kTextAck = 5,
  kReconnectRequest = 6,
  kReconnectResponse = 7
};

// 消息头部结构
struct MessageHeader {
  uint32_t length;     // 整个消息的长度（包括头部）
  uint16_t message_id; // 消息ID
  uint8_t type;         // 消息类型（MessageType）
  uint8_t priority;     // 优先级（0-255，0最高）
  uint32_t timestamp;   // 时间戳（毫秒）
  uint32_t from_id;     // 发送者ID
  uint32_t to_id;       // 接收者ID
};

// 文本消息结构
struct TextMessage {
  MessageHeader header;
  std::string content;
};

// 流数据结构
struct StreamData {
  MessageHeader header;
  uint32_t stream_id;   // 流ID
  uint32_t sequence;     // 序列码
  bool is_last;          // 是否为最后一个分片
  std::string data;      // 流数据
};

// 流确认结构
struct StreamAck {
  MessageHeader header;
  uint32_t stream_id;   // 流ID
  uint32_t sequence;     // 确认的序列码
  bool is_success;       // 是否成功接收
};

// 协议编解码器
class MessageProtocol {
public:
  // 编码文本消息
  static void encodeTextMessage(const TextMessage& msg, Buffer* buf);
  
  // 编码流数据
  static void encodeStreamData(const StreamData& data, Buffer* buf);
  
  // 编码流确认
  static void encodeStreamAck(const StreamAck& ack, Buffer* buf);
  
  // 解码消息头部
  static bool decodeHeader(Buffer* buf, MessageHeader* header);
  
  // 解码文本消息
  static bool decodeTextMessage(Buffer* buf, const MessageHeader& header, TextMessage* msg);
  
  // 解码流数据
  static bool decodeStreamData(Buffer* buf, const MessageHeader& header, StreamData* data);
  
  // 解码流确认
  static bool decodeStreamAck(Buffer* buf, const MessageHeader& header, StreamAck* ack);
  
private:
  // 网络字节序转换
  static uint32_t hostToNetwork32(uint32_t value) {
    return sockets::hostToNetwork32(value);
  }
  
  static uint16_t hostToNetwork16(uint16_t value) {
    return sockets::hostToNetwork16(value);
  }
  
  static uint32_t networkToHost32(uint32_t value) {
    return sockets::networkToHost32(value);
  }
  
  static uint16_t networkToHost16(uint16_t value) {
    return sockets::networkToHost16(value);
  }
};

} // namespace net
} // namespace muduo

#endif // REALTIME_PROXY_MESSAGE_PROTOCOL_H
