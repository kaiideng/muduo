// Copyright 2010, Shuo Chen.  All rights reserved.
// http://code.google.com/p/muduo/
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

// Author: Shuo Chen (chenshuo at chenshuo dot com)
// Modified by: Your Name (yourname at example dot com)

#ifndef MUDUO_EXAMPLES_MESSAGE_BROKER_MESSAGEBROKER_H
#define MUDUO_EXAMPLES_MESSAGE_BROKER_MESSAGEBROKER_H

#include "muduo/net/TcpServer.h"
#include "muduo/net/TcpClient.h"
#include "muduo/base/Atomic.h"
#include "muduo/base/Mutex.h"
#include <unordered_map>
#include <unordered_set>
#include <queue>
#include <string>
#include <memory>

namespace muduo
{
namespace net
{

class MessageBroker : noncopyable
{
public:
  MessageBroker(EventLoop* loop, const InetAddress& listenAddr);
  ~MessageBroker();

  void start();

private:
  // 连接管理相关
  void onClientConnection(const TcpConnectionPtr& conn);
  void onClientMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp time);
  void onBrokerConnection(const TcpConnectionPtr& conn);
  void onBrokerMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp time);

  // 主题订阅相关
  void handleSubscribe(const TcpConnectionPtr& conn, const std::string& topic);
  void handleUnsubscribe(const TcpConnectionPtr& conn, const std::string& topic);

  // 消息路由相关
  void handlePublish(const TcpConnectionPtr& conn, const std::string& topic, const std::string& message);
  void routeMessage(const std::string& topic, const std::string& message, const TcpConnectionPtr& excludeConn = nullptr);

  // 消息缓存相关
  void cacheMessage(const TcpConnectionPtr& conn, const std::string& message);
  void resendCachedMessages(const TcpConnectionPtr& conn);

  // 节点协调相关
  void connectToPeerBroker(const std::string& peerAddr);
  void syncSubscriptionToPeer(const TcpConnectionPtr& peerConn, const std::string& topic, const TcpConnectionPtr& conn);

  // 协议解析相关
  enum CommandType { kSubscribe, kUnsubscribe, kPublish, kSyncSubscribe, kSyncUnsubscribe };
  struct Command
  {
    CommandType type;
    std::string topic;
    std::string message;
    std::string connId;
  };
  Command parseCommand(const std::string& data);
  std::string serializeCommand(const Command& cmd);

  TcpServer server_; // 客户端连接服务器
  std::unordered_map<std::string, TcpClientPtr> peerBrokers_; // 其他代理节点连接

  // 订阅关系：topic -> 连接集合
  MutexLock subscriptionMutex_;
  std::unordered_map<std::string, std::unordered_set<TcpConnectionPtr>> subscriptions_ GUARDED_BY(subscriptionMutex_);

  // 连接ID映射：connId -> 连接指针
  MutexLock connIdMutex_;
  std::unordered_map<std::string, TcpConnectionPtr> connIdMap_ GUARDED_BY(connIdMutex_);

  // 消息缓存：连接ID -> 消息队列
  MutexLock cacheMutex_;
  std::unordered_map<std::string, std::queue<std::string>> messageCache_ GUARDED_BY(cacheMutex_);

  AtomicInt32 nextConnId_;
};

} // namespace net
} // namespace muduo

#endif // MUDUO_EXAMPLES_MESSAGE_BROKER_MESSAGEBROKER_H
