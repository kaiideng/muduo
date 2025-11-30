// Copyright 2010, Shuo Chen.  All rights reserved.
// http://code.google.com/p/muduo/
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

// Author: Shuo Chen (chenshuo at chenshuo dot com)
// Modified by: Your Name

#include "MessageBroker.h"
#include "muduo/base/Logging.h"
#include "muduo/base/Atomic.h"
#include "muduo/net/InetAddress.h"
#include <sstream>
#include <algorithm>

using namespace muduo;
using namespace muduo::net;

namespace
{
AtomicInt64 s_messageId;
}

MessageBroker::MessageBroker(EventLoop* loop, const InetAddress& listenAddr, const std::string& brokerId)
  : loop_(loop),
    server_(loop, listenAddr, "MessageBroker"),
    brokerId_(brokerId)
{
  server_.setConnectionCallback(
      std::bind(&MessageBroker::onClientConnection, this, _1));
  server_.setMessageCallback(
      std::bind(&MessageBroker::onClientMessage, this, _1, _2, _3));
  server_.setWriteCompleteCallback(
      std::bind(&MessageBroker::onClientWriteComplete, this, _1));
}

MessageBroker::~MessageBroker()
{
}

void MessageBroker::start()
{
  server_.start();
  LOG_INFO << "MessageBroker " << brokerId_ << " started on " << server_.ipPort();
}

void MessageBroker::onClientConnection(const TcpConnectionPtr& conn)
{
  LOG_INFO << "Client connection " << conn->name() << " from " << conn->peerAddress().toIpPort() << " is " << (conn->connected() ? "UP" : "DOWN");

  MutexLockGuard lock(mutex_);
  if (conn->connected())
  {
    auto clientContext = std::make_shared<ClientContext>();
    clientContext->conn = conn;
    clientContext->connected = true;
    clients_[conn->name()] = clientContext;
  }
  else
  {
    auto it = clients_.find(conn->name());
    if (it != clients_.end())
    {
      // 从所有订阅的主题中移除该客户端
      for (const auto& topic : it->second->topics)
      {
        auto topicIt = topicSubscribers_.find(topic);
        if (topicIt != topicSubscribers_.end())
        {
          topicIt->second.erase(conn->name());
          if (topicIt->second.empty())
          {
            topicSubscribers_.erase(topicIt);
          }
        }
      }
      clients_.erase(it);
    }
  }
}

void MessageBroker::onClientMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp time)
{
  while (true)
  {
    const char* crlf = buf->findCRLF();
    if (crlf == nullptr)
    {
      break;
    }
    std::string line(buf->peek(), crlf);
    buf->retrieveUntil(crlf + 2);

    LOG_DEBUG << "Received message from client " << conn->name() << ": " << line;

    // 解析命令
    std::istringstream iss(line);
    std::string command;
    iss >> command;

    if (command == "SUBSCRIBE")
    {
      std::string topic;
      iss >> topic;
      handleSubscribe(conn, topic);
    }
    else if (command == "UNSUBSCRIBE")
    {
      std::string topic;
      iss >> topic;
      handleUnsubscribe(conn, topic);
    }
    else if (command == "PUBLISH")
    {
      std::string topic, content;
      iss >> topic;
      // 读取剩余的内容
      std::getline(iss, content);
      if (!content.empty() && content[0] == ' ')
      {
        content.erase(0, 1);
      }

      Message message;
      message.id = generateMessageId();
      message.topic = topic;
      message.content = content;
      message.timestamp = time;

      handlePublish(conn, message);
    }
    else if (command == "QUERY")
    {
      std::string topic;
      iss >> topic;
      handleQuery(conn, topic);
    }
    else
    {
      LOG_WARN << "Unknown command from client " << conn->name() << ": " << command;
      conn->send("ERROR Unknown command\r\n");
    }
  }
}

void MessageBroker::onClientWriteComplete(const TcpConnectionPtr& conn)
{
  MutexLockGuard lock(mutex_);
  auto it = clients_.find(conn->name());
  if (it != clients_.end() && !it->second->pendingMessages.empty())
  {
    // 继续发送未送达的消息
    const Message& message = it->second->pendingMessages.front();
    std::string serialized = serializeMessage(message);
    conn->send(serialized);
    it->second->pendingMessages.pop();
  }
}

void MessageBroker::onBrokerConnection(const TcpConnectionPtr& conn)
{
  LOG_INFO << "Broker connection " << conn->name() << " from " << conn->peerAddress().toIpPort() << " is " << (conn->connected() ? "UP" : "DOWN");

  // TODO: 处理代理节点连接
}

void MessageBroker::onBrokerMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp time)
{
  // TODO: 处理来自其他代理节点的消息
}

void MessageBroker::handleSubscribe(const TcpConnectionPtr& conn, const std::string& topic)
{
  MutexLockGuard lock(mutex_);
  auto it = clients_.find(conn->name());
  if (it != clients_.end())
  {
    it->second->topics.insert(topic);
    topicSubscribers_[topic].insert(conn->name());
    LOG_INFO << "Client " << conn->name() << " subscribed to topic " << topic;
    conn->send("SUBSCRIBED " + topic + "\r\n");
  }
  else
  {
    LOG_WARN << "Subscribe request from unknown client " << conn->name();
    conn->send("ERROR Unknown client\r\n");
  }
}

void MessageBroker::handleUnsubscribe(const TcpConnectionPtr& conn, const std::string& topic)
{
  MutexLockGuard lock(mutex_);
  auto it = clients_.find(conn->name());
  if (it != clients_.end())
  {
    it->second->topics.erase(topic);
    auto topicIt = topicSubscribers_.find(topic);
    if (topicIt != topicSubscribers_.end())
    {
      topicIt->second.erase(conn->name());
      if (topicIt->second.empty())
      {
        topicSubscribers_.erase(topicIt);
      }
    }
    LOG_INFO << "Client " << conn->name() << " unsubscribed from topic " << topic;
    conn->send("UNSUBSCRIBED " + topic + "\r\n");
  }
  else
  {
    LOG_WARN << "Unsubscribe request from unknown client " << conn->name();
    conn->send("ERROR Unknown client\r\n");
  }
}

void MessageBroker::handlePublish(const TcpConnectionPtr& conn, const Message& message)
{
  LOG_INFO << "Client " << conn->name() << " published message to topic " << message.topic << ": " << message.content;

  MutexLockGuard lock(mutex_);
  // 检查消息是否已经处理过（去重）
  if (processedMessages_.count(message.id) > 0)
  {
    LOG_DEBUG << "Message " << message.id << " already processed, skipping";
    return;
  }
  processedMessages_.insert(message.id);

  // 转发消息给订阅该主题的客户端
  forwardMessageToClients(message);

  // 转发消息给其他代理节点
  forwardMessageToBrokers(message);
}

void MessageBroker::handleQuery(const TcpConnectionPtr& conn, const std::string& topic)
{
  MutexLockGuard lock(mutex_);
  auto topicIt = topicSubscribers_.find(topic);
  int subscriberCount = (topicIt != topicSubscribers_.end()) ? static_cast<int>(topicIt->second.size()) : 0;
  conn->send("QUERY_RESPONSE " + topic + " " + std::to_string(subscriberCount) + "\r\n");
  LOG_INFO << "Client " << conn->name() << " queried topic " << topic << ", " << subscriberCount << " subscribers";
}

void MessageBroker::forwardMessageToClients(const Message& message)
{
  auto topicIt = topicSubscribers_.find(message.topic);
  if (topicIt == topicSubscribers_.end())
  {
    LOG_DEBUG << "No subscribers for topic " << message.topic;
    return;
  }

  std::string serialized = serializeMessage(message);

  for (const auto& clientName : topicIt->second)
  {
    auto clientIt = clients_.find(clientName);
    if (clientIt != clients_.end() && clientIt->second->connected)
    {
      // 如果客户端的输出缓冲区为空，直接发送消息
      // 否则，将消息加入到未送达队列
      if (clientIt->second->conn->outputBuffer()->readableBytes() == 0)
      {
        clientIt->second->conn->send(serialized);
      }
      else
      {
        clientIt->second->pendingMessages.push(message);
        LOG_DEBUG << "Message " << message.id << " queued for client " << clientName;
      }
    }
  }
}

void MessageBroker::forwardMessageToBrokers(const Message& message)
{
  // TODO: 实现跨代理节点的消息路由
  // 需要考虑消息去重，确保同一主题消息在多代理间不重复投递
}

void MessageBroker::resendPendingMessages(const TcpConnectionPtr& conn)
{
  MutexLockGuard lock(mutex_);
  auto it = clients_.find(conn->name());
  if (it != clients_.end() && !it->second->pendingMessages.empty())
  {
    LOG_INFO << "Resending " << it->second->pendingMessages.size() << " pending messages to client " << conn->name();
    while (!it->second->pendingMessages.empty())
    {
      const Message& message = it->second->pendingMessages.front();
      std::string serialized = serializeMessage(message);
      conn->send(serialized);
      it->second->pendingMessages.pop();
    }
  }
}

std::string MessageBroker::serializeMessage(const Message& message)
{
  std::ostringstream oss;
  oss << "MESSAGE " << message.id << " " << message.topic << " " << message.timestamp.microSecondsSinceEpoch() << " " << message.content << "\r\n";
  return oss.str();
}

Message MessageBroker::deserializeMessage(const std::string& data)
{
  Message message;
  std::istringstream iss(data);
  std::string command;
  int64_t timestamp;
  iss >> command >> message.id >> message.topic >> timestamp;
  std::getline(iss, message.content);
  if (!message.content.empty() && message.content[0] == ' ')
  {
    message.content.erase(0, 1);
  }
  message.timestamp = Timestamp(timestamp);
  return message;
}

std::string MessageBroker::generateMessageId()
{
  int64_t id = s_messageId.incrementAndGet();
  return brokerId_ + ":" + std::to_string(id);
}
