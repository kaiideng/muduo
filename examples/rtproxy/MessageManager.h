#ifndef MUDUO_EXAMPLES_RTPROXY_MESSAGEMANAGER_H
#define MUDUO_EXAMPLES_RTPROXY_MESSAGEMANAGER_H

#include "muduo/base/noncopyable.h"
#include "muduo/base/Mutex.h"
#include "muduo/net/Buffer.h"
#include <unordered_map>
#include <deque>
#include <string>
#include <memory>

namespace muduo {
namespace net {

struct TextMessage {
  TextMessage(uint32_t seq, const std::string& content, int64_t timestamp)
    : sequenceNumber(seq), content(content), timestamp(timestamp) {} 
  
  uint32_t sequenceNumber;
  std::string content;
  int64_t timestamp;
};

typedef std::shared_ptr<TextMessage> TextMessagePtr;

class MessageManager : noncopyable {
public:
  MessageManager(size_t maxCacheSize = 1000); // 默认缓存1000条消息
  ~MessageManager();

  // 添加文本消息到缓存
  void addMessage(const std::string& targetId, const TextMessagePtr& message);
  
  // 获取指定目标ID的所有缓存消息
  std::deque<TextMessagePtr> getMessages(const std::string& targetId);
  
  // 获取指定目标ID的未读消息数量
  size_t getUnreadMessageCount(const std::string& targetId);
  
  // 标记指定目标ID的消息为已读（从缓存中移除）
  void markMessagesAsRead(const std::string& targetId);
  
  // 清理过期的消息（超过maxCacheSize的旧消息）
  void cleanupExpiredMessages(const std::string& targetId);
  
  // 清理所有过期的消息
  void cleanupAllExpiredMessages();
  
  // 获取消息的统计信息
  struct MessageStats {
    uint32_t totalMessages;
    uint32_t cachedMessages;
    uint32_t deliveredMessages;
    uint32_t retransmittedMessages;
    int64_t lastMessageTimestamp;
  };
  
  MessageStats getMessageStats(const std::string& targetId);
  
private:
  struct TargetInfo {
    TargetInfo() 
      : totalMessages(0), 
        cachedMessages(0), 
        deliveredMessages(0), 
        retransmittedMessages(0), 
        lastMessageTimestamp(0) {} 
    
    std::deque<TextMessagePtr> messages; // 消息队列，先进先出
    uint32_t totalMessages;
    uint32_t cachedMessages;
    uint32_t deliveredMessages;
    uint32_t retransmittedMessages;
    int64_t lastMessageTimestamp;
  };
  
  typedef std::unordered_map<std::string, TargetInfo> TargetMap;
  
  size_t maxCacheSize_;
  MutexLock mutex_;
  TargetMap targets_ GUARDED_BY(mutex_);
};

} // namespace net
} // namespace muduo

#endif // MUDUO_EXAMPLES_RTPROXY_MESSAGEMANAGER_H
