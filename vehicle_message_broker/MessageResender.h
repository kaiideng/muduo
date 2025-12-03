// Copyright (c) 2024 Vehicle Message Broker Project
// Use of this source code is governed by a BSD-style license

#ifndef MESSAGE_RESENDER_H
#define MESSAGE_RESENDER_H

#include "muduo/base/Types.h"
#include "muduo/base/Atomic.h"
#include "muduo/base/Mutex.h"
#include <map>
#include <queue>
#include <string>
#include <functional>

namespace muduo
{
namespace net
{

struct PendingMessage
{
  PendingMessage() : priority(0), timestamp(0) {}
  PendingMessage(const std::string& msg, int pri)
    : message(msg), priority(pri), timestamp(Timestamp::now().microSecondsSinceEpoch()) {}
  
  std::string message;
  int priority;
  int64_t timestamp;
};

class MessageResender : noncopyable
{
public:
  using SendMessageCallback = std::function<void(const std::string& terminalId, const std::string& message, int priority)>;
  
  MessageResender();
  ~MessageResender();
  
  // 设置消息发送回调
  void setSendMessageCallback(const SendMessageCallback& callback);
  
  // 添加待发送消息（终端离线时）
  void addPendingMessage(const std::string& terminalId, const std::string& message, int priority);
  
  // 终端上线时，补发所有待发送消息
  void resendMessages(const std::string& terminalId);
  
  // 清空指定终端的待发送消息
  void clearPendingMessages(const std::string& terminalId);
  
  // 清空所有终端的待发送消息
  void clearAllPendingMessages();
  
  // 获取指定终端的待发送消息数量
  int getPendingMessageCount(const std::string& terminalId) const;
  
  // 获取所有终端的待发送消息总数
  int getTotalPendingMessageCount() const;
  
  // 设置消息超时时间（毫秒）
  void setMessageTimeout(int64_t timeoutMs);
  
  // 清理超时的待发送消息
  void cleanupTimeoutMessages();
  
private:
  // 终端ID到待发送消息队列的映射
  std::map<std::string, std::queue<PendingMessage>> pendingMessages_;
  
  SendMessageCallback sendMessageCallback_;  // 消息发送回调
  
  int64_t messageTimeoutMs_;  // 消息超时时间（毫秒）
  
  mutable MutexLock mutex_;  // 保护pendingMessages_的互斥锁
};

}  // namespace net
}  // namespace muduo

#endif  // MESSAGE_RESENDER_H
