// Copyright 2010, Shuo Chen.  All rights reserved.
// http://code.google.com/p/muduo/
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

// Author: Shuo Chen (chenshuo at chenshuo dot com)
// Modified by: Your Name (yourname at example dot com)

#include "MessageBroker.h"
#include "muduo/base/Logging.h"
#include "muduo/net/InetAddress.h"
#include "muduo/net/Buffer.h"
#include <sstream>
#include <algorithm>

using namespace muduo;
using namespace muduo::net;

MessageBroker::MessageBroker(EventLoop* loop, const InetAddress& listenAddr)
  : server_(loop, listenAddr, "MessageBroker"),
    nextConnId_(1)
{
  server_.setConnectionCallback(
      std::bind(&MessageBroker::onClientConnection, this, _1));
  server_.setMessageCallback(
      std::bind(&MessageBroker::onClientMessage, this, _1, _2, _3));
  server_.setThreadNum(4); // 使用4个IO线程处理客户端连接
}

MessageBroker::~MessageBroker()
{
}

void MessageBroker::start()
{
  server_.start();
  LOG_INFO << "MessageBroker started on " << server_.ipPort();
  
  // 这里可以添加连接到其他代理节点的代码
  // connectToPeerBroker("127.0.0.1:9999");
}

void MessageBroker::onClientConnection(const TcpConnectionPtr& conn)
{
  if (conn->connected())
  {
    LOG_INFO << "Client connection established: " << conn->peerAddress().toIpPort();
    
    // 为新连接分配唯一ID
    std::string connId = "conn_" + std::to_string(nextConnId_.incrementAndGet());
    conn->setContext(connId);
    
    // 添加到连接ID映射
    { 
      MutexLockGuard lock(connIdMutex_);
      connIdMap_[connId] = conn;
    }
  }
  else
  {
    LOG_INFO << "Client connection closed: " << conn->peerAddress().toIpPort();
    
    // 从所有订阅中移除该连接
    std::string connId = boost::any_cast<std::string>(conn->getContext());
    { 
      MutexLockGuard lock(subscriptionMutex_);
      for (auto& entry : subscriptions_)
      {
        entry.second.erase(conn);
      }
    }
    
    // 从连接ID映射中移除
    { 
      MutexLockGuard lock(connIdMutex_);
      connIdMap_.erase(connId);
    }
    
    // 从消息缓存中移除
    { 
      MutexLockGuard lock(cacheMutex_);
      messageCache_.erase(connId);
    }
  }
}

void MessageBroker::onClientMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp time)
{
  while (buf->readableBytes() > 0)
  {
    // 简单的协议解析：命令类型|主题|消息内容
    const char* crlf = buf->findCRLF();
    if (crlf == nullptr)
    {
      break; // 等待完整的命令
    }
    
    std::string data(buf->peek(), crlf - buf->peek());
    buf->retrieveUntil(crlf + 2); // 跳过CRLF
    
    try
    {
      Command cmd = parseCommand(data);
      switch (cmd.type)
      {
        case kSubscribe:
          handleSubscribe(conn, cmd.topic);
          break;
        case kUnsubscribe:
          handleUnsubscribe(conn, cmd.topic);
          break;
        case kPublish:
          handlePublish(conn, cmd.topic, cmd.message);
          break;
        default:
          LOG_WARN << "Unknown command type: " << static_cast<int>(cmd.type);
          break;
      }
    }
    catch (const std::exception& e)
    {
      LOG_ERROR << "Failed to parse command: " << data << ", error: " << e.what();
    }
  }
}

void MessageBroker::onBrokerConnection(const TcpConnectionPtr& conn)
{
  if (conn->connected())
  {
    LOG_INFO << "Broker connection established: " << conn->peerAddress().toIpPort();
  }
  else
  {
    LOG_INFO << "Broker connection closed: " << conn->peerAddress().toIpPort();
    
    // 从peerBrokers_中移除
    std::string peerAddr = conn->peerAddress().toIpPort();
    auto it = peerBrokers_.find(peerAddr);
    if (it != peerBrokers_.end())
    {
      peerBrokers_.erase(it);
    }
  }
}

void MessageBroker::onBrokerMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp time)
{
  while (buf->readableBytes() > 0)
  {
    const char* crlf = buf->findCRLF();
    if (crlf == nullptr)
    {
      break;
    }
    
    std::string data(buf->peek(), crlf - buf->peek());
    buf->retrieveUntil(crlf + 2);
    
    try
    {
      Command cmd = parseCommand(data);
      switch (cmd.type)
      {
        case kSyncSubscribe:
          // 处理其他代理节点同步的订阅信息
          { 
            MutexLockGuard lock(connIdMutex_);
            auto it = connIdMap_.find(cmd.connId);
            if (it != connIdMap_.end())
            {
              handleSubscribe(it->second, cmd.topic);
            }
          }
          break;
        case kSyncUnsubscribe:
          // 处理其他代理节点同步的取消订阅信息
          { 
            MutexLockGuard lock(connIdMutex_);
            auto it = connIdMap_.find(cmd.connId);
            if (it != connIdMap_.end())
            {
              handleUnsubscribe(it->second, cmd.topic);
            }
          }
          break;
        case kPublish:
          // 转发其他代理节点的消息
          routeMessage(cmd.topic, cmd.message, conn);
          break;
        default:
          LOG_WARN << "Unknown broker command type: " << static_cast<int>(cmd.type);
          break;
      }
    }
    catch (const std::exception& e)
    {
      LOG_ERROR << "Failed to parse broker command: " << data << ", error: " << e.what();
    }
  }
}

void MessageBroker::handleSubscribe(const TcpConnectionPtr& conn, const std::string& topic)
{
  LOG_INFO << "Client " << conn->peerAddress().toIpPort() << " subscribed to topic: " << topic;
  
  { 
    MutexLockGuard lock(subscriptionMutex_);
    subscriptions_[topic].insert(conn);
  }
  
  // 同步订阅信息到其他代理节点
  std::string connId = boost::any_cast<std::string>(conn->getContext());
  Command cmd;
  cmd.type = kSyncSubscribe;
  cmd.topic = topic;
  cmd.connId = connId;
  std::string serialized = serializeCommand(cmd);
  
  for (auto& entry : peerBrokers_)
  {
    entry.second->connection()->send(serialized + "\r\n");
  }
}

void MessageBroker::handleUnsubscribe(const TcpConnectionPtr& conn, const std::string& topic)
{
  LOG_INFO << "Client " << conn->peerAddress().toIpPort() << " unsubscribed from topic: " << topic;
  
  { 
    MutexLockGuard lock(subscriptionMutex_);
    auto it = subscriptions_.find(topic);
    if (it != subscriptions_.end())
    {
      it->second.erase(conn);
      if (it->second.empty())
      {
        subscriptions_.erase(it);
      }
    }
  }
  
  // 同步取消订阅信息到其他代理节点
  std::string connId = boost::any_cast<std::string>(conn->getContext());
  Command cmd;
  cmd.type = kSyncUnsubscribe;
  cmd.topic = topic;
  cmd.connId = connId;
  std::string serialized = serializeCommand(cmd);
  
  for (auto& entry : peerBrokers_)
  {
    entry.second->connection()->send(serialized + "\r\n");
  }
}

void MessageBroker::handlePublish(const TcpConnectionPtr& conn, const std::string& topic, const std::string& message)
{
  LOG_TRACE << "Client " << conn->peerAddress().toIpPort() << " published message to topic: " << topic << ", message: " << message;
  
  // 路由消息到本地订阅者
  routeMessage(topic, message, conn);
  
  // 转发消息到其他代理节点
  Command cmd;
  cmd.type = kPublish;
  cmd.topic = topic;
  cmd.message = message;
  std::string serialized = serializeCommand(cmd);
  
  for (auto& entry : peerBrokers_)
  {
    entry.second->connection()->send(serialized + "\r\n");
  }
}

void MessageBroker::routeMessage(const std::string& topic, const std::string& message, const TcpConnectionPtr& excludeConn)
{
  std::unordered_set<TcpConnectionPtr> conns;
  
  { 
    MutexLockGuard lock(subscriptionMutex_);
    auto it = subscriptions_.find(topic);
    if (it != subscriptions_.end())
    {
      conns = it->second;
    }
  }
  
  // 发送消息到所有订阅者，排除指定连接
  for (const TcpConnectionPtr& conn : conns)
  {
    if (conn != excludeConn && conn->connected())
    {
      std::string data = "PUBLISH|" + topic + "|" + message + "\r\n";
      conn->send(data);
      
      // 如果发送队列已满，缓存消息
      if (conn->outputBuffer()->readableBytes() > 1024 * 1024) // 1MB阈值
      {
        cacheMessage(conn, data);
      }
    }
  }
}

void MessageBroker::cacheMessage(const TcpConnectionPtr& conn, const std::string& message)
{
  std::string connId = boost::any_cast<std::string>(conn->getContext());
  
  { 
    MutexLockGuard lock(cacheMutex_);
    auto& queue = messageCache_[connId];
    if (queue.size() < 1000) // 最多缓存1000条消息
    {
      queue.push(message);
      LOG_TRACE << "Cached message for conn " << connId << ", cache size: " << queue.size();
    }
    else
    {
      LOG_WARN << "Message cache full for conn " << connId << ", dropping message";
    }
  }
}

void MessageBroker::resendCachedMessages(const TcpConnectionPtr& conn)
{
  std::string connId = boost::any_cast<std::string>(conn->getContext());
  
  { 
    MutexLockGuard lock(cacheMutex_);
    auto it = messageCache_.find(connId);
    if (it != messageCache_.end())
    {
      auto& queue = it->second;
      while (!queue.empty() && conn->connected())
      {
        const std::string& message = queue.front();
        conn->send(message);
        queue.pop();
        LOG_TRACE << "Resent cached message for conn " << connId << ", remaining cache size: " << queue.size();
      }
      
      if (queue.empty())
      {
        messageCache_.erase(it);
      }
    }
  }
}

void MessageBroker::connectToPeerBroker(const std::string& peerAddr)
{
  size_t colonPos = peerAddr.find(':');
  if (colonPos == std::string::npos)
  {
    LOG_ERROR << "Invalid peer address: " << peerAddr;
    return;
  }
  
  std::string ip = peerAddr.substr(0, colonPos);
  uint16_t port = static_cast<uint16_t>(std::stoi(peerAddr.substr(colonPos + 1)));
  
  EventLoop* loop = server_.getLoop();
  InetAddress peerInetAddr(ip, port);
  
  TcpClientPtr client(new TcpClient(loop, peerInetAddr, "PeerBroker"));
  client->setConnectionCallback(
      std::bind(&MessageBroker::onBrokerConnection, this, _1));
  client->setMessageCallback(
      std::bind(&MessageBroker::onBrokerMessage, this, _1, _2, _3));
  
  peerBrokers_[peerAddr] = client;
  client->connect();
  
  LOG_INFO << "Connecting to peer broker: " << peerAddr;
}

MessageBroker::Command MessageBroker::parseCommand(const std::string& data)
{
  Command cmd;
  size_t firstPipe = data.find('|');
  if (firstPipe == std::string::npos)
  {
    throw std::runtime_error("Invalid command format");
  }
  
  std::string typeStr = data.substr(0, firstPipe);
  if (typeStr == "SUBSCRIBE")
  {
    cmd.type = kSubscribe;
  }
  else if (typeStr == "UNSUBSCRIBE")
  {
    cmd.type = kUnsubscribe;
  }
  else if (typeStr == "PUBLISH")
  {
    cmd.type = kPublish;
  }
  else if (typeStr == "SYNCSUBSCRIBE")
  {
    cmd.type = kSyncSubscribe;
  }
  else if (typeStr == "SYNCUNSUBSCRIBE")
  {
    cmd.type = kSyncUnsubscribe;
  }
  else
  {
    throw std::runtime_error("Unknown command type: " + typeStr);
  }
  
  size_t secondPipe = data.find('|', firstPipe + 1);
  if (secondPipe == std::string::npos)
  {
    if (cmd.type == kPublish || cmd.type == kSyncSubscribe || cmd.type == kSyncUnsubscribe)
    {
      throw std::runtime_error("Invalid command format");
    }
    cmd.topic = data.substr(firstPipe + 1);
  }
  else
  {
    cmd.topic = data.substr(firstPipe + 1, secondPipe - firstPipe - 1);
    cmd.message = data.substr(secondPipe + 1);
  }
  
  return cmd;
}

std::string MessageBroker::serializeCommand(const Command& cmd)
{
  std::ostringstream oss;
  switch (cmd.type)
  {
    case kSubscribe:
      oss << "SUBSCRIBE|" << cmd.topic;
      break;
    case kUnsubscribe:
      oss << "UNSUBSCRIBE|" << cmd.topic;
      break;
    case kPublish:
      oss << "PUBLISH|" << cmd.topic << "|" << cmd.message;
      break;
    case kSyncSubscribe:
      oss << "SYNCSUBSCRIBE|" << cmd.topic << "|" << cmd.connId;
      break;
    case kSyncUnsubscribe:
      oss << "SYNCUNSUBSCRIBE|" << cmd.topic << "|" << cmd.connId;
      break;
  }
  return oss.str();
}
