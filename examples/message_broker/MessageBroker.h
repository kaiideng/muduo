// Copyright 2010, Shuo Chen.  All rights reserved.
// http://code.google.com/p/muduo/
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

// Author: Shuo Chen (chenshuo at chenshuo dot com)
// Modified by: Your Name

#ifndef MUDUO_EXAMPLES_MESSAGE_BROKER_MESSAGEBROKER_H
#define MUDUO_EXAMPLES_MESSAGE_BROKER_MESSAGEBROKER_H

#include "muduo/base/noncopyable.h"
#include "muduo/base/Mutex.h"
#include "muduo/net/TcpServer.h"
#include "muduo/net/TcpClient.h"
#include "muduo/net/EventLoop.h"
#include <unordered_map>
#include <unordered_set>
#include <queue>
#include <string>
#include <memory>

namespace muduo
{
namespace net
{

// 消息结构
struct Message
{
  std::string id;        // 消息ID，用于去重
  std::string topic;     // 消息主题
  std::string content;   // 消息内容
  Timestamp timestamp;   // 消息时间戳
};

// 客户端连接上下文
struct ClientContext
{
  TcpConnectionPtr conn;                     // 连接指针
  std::unordered_set<std::string> topics;    // 订阅的主题
  std::queue<Message> pendingMessages;       // 未送达的消息队列
  bool connected;                            // 连接状态
};

// 代理节点信息
struct BrokerNode
{
  std::string id;        // 节点ID
  InetAddress address;   // 节点地址
  TcpConnectionPtr conn; // 与该节点的连接
};

class MessageBroker : noncopyable
{
public:
  MessageBroker(EventLoop* loop, const InetAddress& listenAddr, const std::string& brokerId);
  ~MessageBroker();

  void start();

private:
  // 客户端连接回调
  void onClientConnection(const TcpConnectionPtr& conn);
  // 客户端消息回调
  void onClientMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp time);
  // 客户端写完成回调
  void onClientWriteComplete(const TcpConnectionPtr& conn);

  // 代理节点连接回调
  void onBrokerConnection(const TcpConnectionPtr& conn);
  // 代理节点消息回调
  void onBrokerMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp time);

  // 处理客户端订阅请求
  void handleSubscribe(const TcpConnectionPtr& conn, const std::string& topic);
  // 处理客户端取消订阅请求
  void handleUnsubscribe(const TcpConnectionPtr& conn, const std::string& topic);
  // 处理客户端发布消息请求
  void handlePublish(const TcpConnectionPtr& conn, const Message& message);
  // 处理客户端查询请求
  void handleQuery(const TcpConnectionPtr& conn, const std::string& topic);

  // 转发消息给订阅该主题的客户端
  void forwardMessageToClients(const Message& message);
  // 转发消息给其他代理节点
  void forwardMessageToBrokers(const Message& message);
  // 补发未送达的消息给客户端
  void resendPendingMessages(const TcpConnectionPtr& conn);

  // 序列化消息
  std::string serializeMessage(const Message& message);
  // 反序列化消息
  Message deserializeMessage(const std::string& data);
  // 生成唯一消息ID
  std::string generateMessageId();

  EventLoop* loop_;
  TcpServer server_;                          // 客户端连接服务器
  std::unordered_map<std::string, std::shared_ptr<ClientContext>> clients_;  // 客户端连接映射
  std::unordered_map<std::string, std::unordered_set<std::string>> topicSubscribers_;  // 主题订阅者映射
  std::unordered_set<std::string> processedMessages_;  // 已处理的消息ID，用于去重

  std::string brokerId_;                      // 当前代理节点ID
  std::unordered_map<std::string, BrokerNode> brokerNodes_;  // 其他代理节点信息
  std::unordered_map<std::string, TcpClientPtr> brokerClients_;  // 与其他代理节点的连接

  MutexLock mutex_;                           // 保护共享数据的互斥锁
};

} // namespace net
} // namespace muduo

#endif // MUDUO_EXAMPLES_MESSAGE_BROKER_MESSAGEBROKER_H
