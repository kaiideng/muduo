// Copyright 2010, Shuo Chen.  All rights reserved.
// http://code.google.com/p/muduo/
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#ifndef MUDUO_EXAMPLES_PROXY_MESSAGEPROXY_H
#define MUDUO_EXAMPLES_PROXY_MESSAGEPROXY_H

#include "muduo/net/TcpServer.h"
#include "muduo/net/TcpClient.h"
#include "muduo/base/Atomic.h"
#include "muduo/base/Mutex.h"
#include <map>
#include <set>
#include <queue>
#include <string>

namespace muduo
{
namespace net
{

// 消息结构
struct Message
{
  std::string id;        // 消息唯一ID
  std::string topic;     // 消息主题
  std::string content;   // 消息内容
  Timestamp timestamp;    // 消息发送时间
};

// 订阅者信息
struct Subscriber
{
  TcpConnectionPtr conn;  // 订阅者连接
  std::set<std::string> topics;  // 订阅的主题列表
};

// 消息代理类
class MessageProxy : noncopyable
{
public:
  MessageProxy(EventLoop* loop, const InetAddress& listenAddr);
  ~MessageProxy();

  void start();

private:
  // 连接回调
  void onClientConnection(const TcpConnectionPtr& conn);
  // 消息回调
  void onClientMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp time);

  // 处理发布消息
  void handlePublishMessage(const TcpConnectionPtr& conn, const Message& msg);
  // 处理订阅请求
  void handleSubscribeRequest(const TcpConnectionPtr& conn, const std::string& topic);
  // 处理取消订阅请求
  void handleUnsubscribeRequest(const TcpConnectionPtr& conn, const std::string& topic);

  // 转发消息给订阅者
  void forwardMessageToSubscribers(const Message& msg);
  // 缓存消息（用于重发）
  void cacheMessage(const Message& msg);
  // 重发缓存的消息给订阅者
  void resendCachedMessages(const TcpConnectionPtr& conn);

  // 生成唯一消息ID
  std::string generateMessageId();

  TcpServer server_;

  // 订阅者映射：连接ID -> 订阅者信息
  typedef std::map<std::string, Subscriber> SubscriberMap;
  MutexLock subscriberMutex_;
  SubscriberMap subscribers_;

  // 主题订阅者映射：主题 -> 连接ID集合
  typedef std::map<std::string, std::set<std::string>> TopicSubscriberMap;
  MutexLock topicSubscriberMutex_;
  TopicSubscriberMap topicSubscribers_;

  // 消息缓存：主题 -> 消息队列
  typedef std::map<std::string, std::queue<Message>> MessageCache;
  MutexLock messageCacheMutex_;
  MessageCache messageCache_;

  // 消息ID计数器
  AtomicInt64 messageIdCounter_;

  // 最大缓存消息数
  static const int kMaxCacheMessages = 1000;
};

}  // namespace net
}  // namespace muduo

#endif  // MUDUO_EXAMPLES_PROXY_MESSAGEPROXY_H
