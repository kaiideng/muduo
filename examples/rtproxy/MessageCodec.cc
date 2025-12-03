#include "examples/rtproxy/MessageCodec.h"
#include "muduo/base/Logging.h"
#include "muduo/net/Buffer.h"
#include <boost/any.hpp>
#include <string>
#include <cstring>

using namespace muduo;
using namespace muduo::net;

bool MessageCodec::decode(Buffer* buf, Message* msg) {
  if (buf->readableBytes() < kHeaderLen) {
    return false;
  }

  const char* header = buf->peek();
  uint32_t type = *reinterpret_cast<const uint32_t*>(header);
  uint32_t sourceIdLen = *reinterpret_cast<const uint32_t*>(header + 4);
  uint32_t targetIdLen = *reinterpret_cast<const uint32_t*>(header + 8);
  int64_t timestamp = *reinterpret_cast<const int64_t*>(header + 12);
  uint32_t sequenceNumber = *reinterpret_cast<const uint32_t*>(header + 20);

  size_t totalLen = kHeaderLen + sourceIdLen + targetIdLen;
  if (buf->readableBytes() < totalLen) {
    return false;
  }

  // 解析消息类型
  msg->type = static_cast<MessageType>(type);
  msg->timestamp = timestamp;
  msg->sequenceNumber = sequenceNumber;

  // 解析源ID和目标ID
  const char* data = header + kHeaderLen;
  msg->sourceId = std::string(data, sourceIdLen);
  data += sourceIdLen;
  msg->targetId = std::string(data, targetIdLen);
  data += targetIdLen;

  // 解析负载
  size_t payloadLen = buf->readableBytes() - totalLen;
  switch (msg->type) {
    case MessageType::kAudio:
      msg->payload = decodeAudio(buf, payloadLen);
      break;
    case MessageType::kVideo:
      msg->payload = decodeVideo(buf, payloadLen);
      break;
    case MessageType::kText:
      msg->payload = decodeText(buf, payloadLen);
      break;
    case MessageType::kControl:
      msg->payload = decodeControl(buf, payloadLen);
      break;
    case MessageType::kRetransmitRequest:
      msg->payload = decodeRetransmitRequest(buf, payloadLen);
      break;
    case MessageType::kRetransmitResponse:
      msg->payload = decodeRetransmitResponse(buf, payloadLen);
      break;
    default:
      LOG_WARN << "Unknown message type: " << type;
      buf->retrieve(totalLen + payloadLen);
      return false;
  }

  buf->retrieve(totalLen + payloadLen);
  return true;
}

void MessageCodec::encode(Buffer* buf, const Message& msg) {
  size_t sourceIdLen = msg.sourceId.size();
  size_t targetIdLen = msg.targetId.size();
  size_t payloadLen = 0;

  // 计算负载长度
  switch (msg.type) {
    case MessageType::kAudio:
      payloadLen = boost::any_cast<std::string>(msg.payload).size();
      break;
    case MessageType::kVideo:
      payloadLen = boost::any_cast<std::string>(msg.payload).size();
      break;
    case MessageType::kText:
      payloadLen = boost::any_cast<std::string>(msg.payload).size();
      break;
    case MessageType::kControl:
      payloadLen = sizeof(ControlMessage);
      break;
    case MessageType::kRetransmitRequest:
      payloadLen = sizeof(uint32_t); // sequence number
      break;
    case MessageType::kRetransmitResponse:
      payloadLen = boost::any_cast<std::string>(msg.payload).size();
      break;
    default:
      LOG_WARN << "Unknown message type: " << static_cast<int>(msg.type);
      return;
  }

  size_t totalLen = kHeaderLen + sourceIdLen + targetIdLen + payloadLen;
  if (totalLen > kMaxMessageLen) {
    LOG_WARN << "Message too large: " << totalLen << " bytes";
    return;
  }

  // 预留头部空间
  buf->ensureWritableBytes(totalLen);
  char* header = buf->beginWrite();
  
  // 填充头部
  *reinterpret_cast<uint32_t*>(header) = static_cast<uint32_t>(msg.type);
  *reinterpret_cast<uint32_t*>(header + 4) = static_cast<uint32_t>(sourceIdLen);
  *reinterpret_cast<uint32_t*>(header + 8) = static_cast<uint32_t>(targetIdLen);
  *reinterpret_cast<int64_t*>(header + 12) = msg.timestamp;
  *reinterpret_cast<uint32_t*>(header + 20) = msg.sequenceNumber;
  
  // 填充源ID和目标ID
  char* data = header + kHeaderLen;
  std::memcpy(data, msg.sourceId.data(), sourceIdLen);
  data += sourceIdLen;
  std::memcpy(data, msg.targetId.data(), targetIdLen);
  data += targetIdLen;
  
  // 填充负载
  switch (msg.type) {
    case MessageType::kAudio:
      encodeAudio(buf, msg.payload);
      break;
    case MessageType::kVideo:
      encodeVideo(buf, msg.payload);
      break;
    case MessageType::kText:
      encodeText(buf, msg.payload);
      break;
    case MessageType::kControl:
      encodeControl(buf, msg.payload);
      break;
    case MessageType::kRetransmitRequest:
      encodeRetransmitRequest(buf, msg.payload);
      break;
    case MessageType::kRetransmitResponse:
      encodeRetransmitResponse(buf, msg.payload);
      break;
    default:
      break;
  }
  
  buf->hasWritten(totalLen);
}

void MessageCodec::encodeAudio(Buffer* buf, const boost::any& payload) {
  const std::string& audioData = boost::any_cast<const std::string&>(payload);
  buf->append(audioData.data(), audioData.size());
}

void MessageCodec::encodeVideo(Buffer* buf, const boost::any& payload) {
  const std::string& videoData = boost::any_cast<const std::string&>(payload);
  buf->append(videoData.data(), videoData.size());
}

void MessageCodec::encodeText(Buffer* buf, const boost::any& payload) {
  const std::string& textData = boost::any_cast<const std::string&>(payload);
  buf->append(textData.data(), textData.size());
}

void MessageCodec::encodeControl(Buffer* buf, const boost::any& payload) {
  const ControlMessage& controlMsg = boost::any_cast<const ControlMessage&>(payload);
  buf->append(reinterpret_cast<const char*>(&controlMsg), sizeof(ControlMessage));
}

void MessageCodec::encodeRetransmitRequest(Buffer* buf, const boost::any& payload) {
  uint32_t sequenceNumber = boost::any_cast<uint32_t>(payload);
  buf->append(reinterpret_cast<const char*>(&sequenceNumber), sizeof(uint32_t));
}

void MessageCodec::encodeRetransmitResponse(Buffer* buf, const boost::any& payload) {
  const std::string& data = boost::any_cast<const std::string&>(payload);
  buf->append(data.data(), data.size());
}

boost::any MessageCodec::decodeAudio(Buffer* buf, size_t len) {
  const char* data = buf->peek() + kHeaderLen + 
      *reinterpret_cast<const uint32_t*>(buf->peek() + 4) + 
      *reinterpret_cast<const uint32_t*>(buf->peek() + 8);
  return std::string(data, len);
}

boost::any MessageCodec::decodeVideo(Buffer* buf, size_t len) {
  const char* data = buf->peek() + kHeaderLen + 
      *reinterpret_cast<const uint32_t*>(buf->peek() + 4) + 
      *reinterpret_cast<const uint32_t*>(buf->peek() + 8);
  return std::string(data, len);
}

boost::any MessageCodec::decodeText(Buffer* buf, size_t len) {
  const char* data = buf->peek() + kHeaderLen + 
      *reinterpret_cast<const uint32_t*>(buf->peek() + 4) + 
      *reinterpret_cast<const uint32_t*>(buf->peek() + 8);
  return std::string(data, len);
}

boost::any MessageCodec::decodeControl(Buffer* buf, size_t len) {
  const char* data = buf->peek() + kHeaderLen + 
      *reinterpret_cast<const uint32_t*>(buf->peek() + 4) + 
      *reinterpret_cast<const uint32_t*>(buf->peek() + 8);
  ControlMessage controlMsg;
  std::memcpy(&controlMsg, data, sizeof(ControlMessage));
  return controlMsg;
}

boost::any MessageCodec::decodeRetransmitRequest(Buffer* buf, size_t len) {
  const char* data = buf->peek() + kHeaderLen + 
      *reinterpret_cast<const uint32_t*>(buf->peek() + 4) + 
      *reinterpret_cast<const uint32_t*>(buf->peek() + 8);
  uint32_t sequenceNumber = *reinterpret_cast<const uint32_t*>(data);
  return sequenceNumber;
}

boost::any MessageCodec::decodeRetransmitResponse(Buffer* buf, size_t len) {
  const char* data = buf->peek() + kHeaderLen + 
      *reinterpret_cast<const uint32_t*>(buf->peek() + 4) + 
      *reinterpret_cast<const uint32_t*>(buf->peek() + 8);
  return std::string(data, len);
}
