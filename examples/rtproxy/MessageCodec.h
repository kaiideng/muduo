#ifndef MUDUO_EXAMPLES_RTPROXY_MESSAGECODEC_H
#define MUDUO_EXAMPLES_RTPROXY_MESSAGECODEC_H

#include "muduo/base/noncopyable.h"
#include "muduo/net/Buffer.h"
#include <boost/any.hpp>
#include <string>

namespace muduo {
namespace net {

enum class MessageType {
  kAudio = 0,
  kVideo = 1,
  kText = 2,
  kControl = 3,
  kRetransmitRequest = 4,
  kRetransmitResponse = 5
};

enum class ControlType {
  kClientRegister = 0,
  kServerRegister = 1,
  kHeartbeat = 2,
  kStreamStart = 3,
  kStreamStop = 4
};

struct ControlMessage {
  ControlType type;
  std::string clientId;
  std::string serverId;
  int64_t timestamp;
};

struct Message {
  MessageType type;
  std::string sourceId;
  std::string targetId;
  int64_t timestamp;
  uint32_t sequenceNumber;
  boost::any payload;
};

class MessageCodec : noncopyable {
public:
  static const size_t kHeaderLen = 24;
  static const size_t kMaxMessageLen = 1024 * 1024; // 1MB

  bool decode(Buffer* buf, Message* msg);
  void encode(Buffer* buf, const Message& msg);

private:
  void encodeAudio(Buffer* buf, const boost::any& payload);
  void encodeVideo(Buffer* buf, const boost::any& payload);
  void encodeText(Buffer* buf, const boost::any& payload);
  void encodeControl(Buffer* buf, const boost::any& payload);
  void encodeRetransmitRequest(Buffer* buf, const boost::any& payload);
  void encodeRetransmitResponse(Buffer* buf, const boost::any& payload);

  boost::any decodeAudio(Buffer* buf, size_t len);
  boost::any decodeVideo(Buffer* buf, size_t len);
  boost::any decodeText(Buffer* buf, size_t len);
  boost::any decodeControl(Buffer* buf, size_t len);
  boost::any decodeRetransmitRequest(Buffer* buf, size_t len);
  boost::any decodeRetransmitResponse(Buffer* buf, size_t len);
};

} // namespace net
} // namespace muduo

#endif // MUDUO_EXAMPLES_RTPROXY_MESSAGECODEC_H
