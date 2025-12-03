// Copyright (c) 2024 Vehicle Message Broker Project
// Use of this source code is governed by a BSD-style license

#include "MessageResender.h"
#include "muduo/base/Logging.h"
#include "muduo/base/Timestamp.h"

using namespace muduo;
using namespace muduo::net;

MessageResender::MessageResender()
  : messageTimeoutMs_(300000)  // 默认5分钟超时
{
  LOG_INFO << "MessageResender::MessageResender";
}

MessageResender::~MessageResender()
{
  LOG_INFO << "MessageResender::~MessageResender";
  clearAllPendingMessages();
}

void MessageResender::setSendMessageCallback(const SendMessageCallback& callback)
{
  sendMessageCallback_ = callback;
}

void MessageResender::addPendingMessage(const std::string& terminalId, const std::string& message, int priority)
{
  MutexLockGuard lock(mutex_);
  
  auto it = pendingMessages_.find(terminalId);
  if (it == pendingMessages_.end())
  {
    // 为新终端创建消息队列
    pendingMessages_[terminalId] = std::queue<PendingMessage>();
  }
  
  // 添加待发送消息
  pendingMessages_[terminalId].emplace(message, priority);
  
  LOG_INFO << "Added pending message for terminal: " << terminalId 
           << ", message: " << message 
           << ", priority: " << priority 
           << ", pending count: " << pendingMessages_[terminalId].size();
}

void MessageResender::resendMessages(const std::string& terminalId)
{
  MutexLockGuard lock(mutex_);
  
  auto it = pendingMessages_.find(terminalId);
  if (it == pendingMessages_.end() || it->second.empty())
  {
    LOG_INFO << "No pending messages to resend for terminal: " << terminalId;
    return;
  }
  
  LOG_INFO << "Resending " << it->second.size() << " pending messages for terminal: " << terminalId;
  
  // 补发所有待发送消息
  while (!it->second.empty())
  {
    PendingMessage msg = it->second.front();
    it->second.pop();
    
    // 检查消息是否超时
    int64_t currentTime = Timestamp::now().microSecondsSinceEpoch();
    int64_t messageAge = currentTime - msg.timestamp;
    
    if (messageAge > messageTimeoutMs_ * 1000LL)  // 转换为微秒
    {
      LOG_WARN << "Skipping timeout message for terminal: " << terminalId 
               << ", message: " << msg.message 
               << ", age: " << messageAge / 1000LL << " ms";
      continue;
    }
    
    // 发送消息
    if (sendMessageCallback_)
    {
      sendMessageCallback_(terminalId, msg.message, msg.priority);
      LOG_INFO << "Resent message to terminal: " << terminalId 
               << ", message: " << msg.message 
               << ", priority: " << msg.priority;
    }
    else
    {
      LOG_ERROR << "Send message callback not set, cannot resend message";
      break;
    }
  }
  
  // 清理空队列
  if (it->second.empty())
  {
    pendingMessages_.erase(it);
    LOG_INFO << "Cleaned up empty pending message queue for terminal: " << terminalId;
  }
}

void MessageResender::clearPendingMessages(const std::string& terminalId)
{
  MutexLockGuard lock(mutex_);
  
  auto it = pendingMessages_.find(terminalId);
  if (it != pendingMessages_.end())
  {
    int count = it->second.size();
    pendingMessages_.erase(it);
    LOG_INFO << "Cleared " << count << " pending messages for terminal: " << terminalId;
  }
}

void MessageResender::clearAllPendingMessages()
{
  MutexLockGuard lock(mutex_);
  
  int totalCount = 0;
  for (auto& entry : pendingMessages_)
  {
    totalCount += entry.second.size();
  }
  
  pendingMessages_.clear();
  LOG_INFO << "Cleared all " << totalCount << " pending messages";
}

int MessageResender::getPendingMessageCount(const std::string& terminalId) const
{
  MutexLockGuard lock(mutex_);
  
  auto it = pendingMessages_.find(terminalId);
  if (it != pendingMessages_.end())
  {
    return it->second.size();
  }
  
  return 0;
}

int MessageResender::getTotalPendingMessageCount() const
{
  MutexLockGuard lock(mutex_);
  
  int totalCount = 0;
  for (auto& entry : pendingMessages_)
  {
    totalCount += entry.second.size();
  }
  
  return totalCount;
}

void MessageResender::setMessageTimeout(int64_t timeoutMs)
{
  messageTimeoutMs_ = timeoutMs;
  LOG_INFO << "Set message timeout to " << timeoutMs << " ms";
}

void MessageResender::cleanupTimeoutMessages()
{
  MutexLockGuard lock(mutex_);
  
  int64_t currentTime = Timestamp::now().microSecondsSinceEpoch();
  int cleanedCount = 0;
  
  auto it = pendingMessages_.begin();
  while (it != pendingMessages_.end())
  {
    auto& queue = it->second;
    bool hasTimeout = false;
    
    // 检查队列中的超时消息
    while (!queue.empty())
    {
      PendingMessage& msg = queue.front();
      int64_t messageAge = currentTime - msg.timestamp;
      
      if (messageAge > messageTimeoutMs_ * 1000LL)  // 转换为微秒
      {
        LOG_WARN << "Cleaning up timeout message for terminal: " << it->first 
                 << ", message: " << msg.message 
                 << ", age: " << messageAge / 1000LL << " ms";
        
        queue.pop();
        cleanedCount++;
        hasTimeout = true;
      }
      else
      {
        // 队列是按时间顺序排列的，后面的消息不会超时
        break;
      }
    }
    
    // 清理空队列
    if (queue.empty())
    {
      LOG_INFO << "Cleaned up empty pending message queue for terminal: " << it->first;
      it = pendingMessages_.erase(it);
    }
    else
    {
      ++it;
    }
  }
  
  if (cleanedCount > 0)
  {
    LOG_INFO << "Cleaned up " << cleanedCount << " timeout pending messages";
  }
}
