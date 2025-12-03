#include "examples/rtproxy/MessageManager.h"
#include "muduo/base/Logging.h"

using namespace muduo;
using namespace muduo::net;

MessageManager::MessageManager(size_t maxCacheSize)
  : maxCacheSize_(maxCacheSize) {
}

MessageManager::~MessageManager() {
}

void MessageManager::addMessage(const std::string& targetId, const TextMessagePtr& message) {
  MutexLockGuard lock(mutex_);
  TargetInfo& targetInfo = targets_[targetId];
  
  // 添加消息到缓存
  targetInfo.messages.push_back(message);
  targetInfo.totalMessages++;
  targetInfo.cachedMessages++;
  targetInfo.lastMessageTimestamp = message->timestamp;
  
  // 清理过期的消息
  cleanupExpiredMessages(targetId);
}

std::deque<TextMessagePtr> MessageManager::getMessages(const std::string& targetId) {
  MutexLockGuard lock(mutex_);
  auto targetIt = targets_.find(targetId);
  if (targetIt == targets_.end()) {
    return std::deque<TextMessagePtr>();
  }
  
  TargetInfo& targetInfo = targetIt->second;
  std::deque<TextMessagePtr> messages = targetInfo.messages;
  
  // 标记为已投递
  targetInfo.deliveredMessages += messages.size();
  targetInfo.retransmittedMessages += messages.size(); // 补发的消息也算重传
  
  return messages;
}

size_t MessageManager::getUnreadMessageCount(const std::string& targetId) {
  MutexLockGuard lock(mutex_);
  auto targetIt = targets_.find(targetId);
  if (targetIt == targets_.end()) {
    return 0;
  }
  
  return targetIt->second.cachedMessages;
}

void MessageManager::markMessagesAsRead(const std::string& targetId) {
  MutexLockGuard lock(mutex_);
  auto targetIt = targets_.find(targetId);
  if (targetIt == targets_.end()) {
    return;
  }
  
  TargetInfo& targetInfo = targetIt->second;
  targetInfo.cachedMessages -= targetInfo.messages.size();
  targetInfo.messages.clear();
}

void MessageManager::cleanupExpiredMessages(const std::string& targetId) {
  MutexLockGuard lock(mutex_);
  auto targetIt = targets_.find(targetId);
  if (targetIt == targets_.end()) {
    return;
  }
  
  TargetInfo& targetInfo = targetIt->second;
  
  // 如果缓存的消息数量超过maxCacheSize，删除最旧的消息
  while (targetInfo.messages.size() > maxCacheSize_) {
    targetInfo.messages.pop_front();
    targetInfo.cachedMessages--;
  }
}

void MessageManager::cleanupAllExpiredMessages() {
  MutexLockGuard lock(mutex_);
  for (auto& target : targets_) {
    cleanupExpiredMessages(target.first);
  }
}

MessageManager::MessageStats MessageManager::getMessageStats(const std::string& targetId) {
  MessageStats stats = {0, 0, 0, 0, 0};
  MutexLockGuard lock(mutex_);
  
  auto targetIt = targets_.find(targetId);
  if (targetIt == targets_.end()) {
    return stats;
  }
  
  const TargetInfo& targetInfo = targetIt->second;
  stats.totalMessages = targetInfo.totalMessages;
  stats.cachedMessages = targetInfo.cachedMessages;
  stats.deliveredMessages = targetInfo.deliveredMessages;
  stats.retransmittedMessages = targetInfo.retransmittedMessages;
  stats.lastMessageTimestamp = targetInfo.lastMessageTimestamp;
  
  return stats;
}
