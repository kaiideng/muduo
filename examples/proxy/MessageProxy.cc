// Copyright 2010, Shuo Chen.  All rights reserved.
// http://code.google.com/p/muduo/
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include "examples/proxy/MessageProxy.h"
#include "muduo/base/Logging.h"
#include "muduo/base/Thread.h"
#include "muduo/net/Buffer.h"
#include "muduo/net/InetAddress.h"
#include "muduo/net/TcpConnection.h"
#include "muduo/net/TcpServer.h"
#include <sstream>
#include <iostream>

using namespace muduo;
using namespace muduo::net;

// 消息格式：类型|主题|内容
// 类型：PUBLISH（发布）、SUBSCRIBE（订阅）、UNSUBSCRIBE（取消订阅）

MessageProxy::MessageProxy(EventLoop* loop, const InetAddress& listenAddr)
  : server_(loop, listenAddr, "MessageProxy"),
    messageIdCounter_(0)
{
  server_.setConnectionCallback(
      std::bind(&MessageProxy::onClientConnection, this, _1));
  server_.setMessageCallback(
      std::bind(&MessageProxy::onClientMessage, this, _1, _2, _3));
  // 设置线程数为CPU核心数的2倍，提高并发处理能力
  server_.setThreadNum(Thread::numCreated() * 2);
}

MessageProxy::~MessageProxy()
{
}

void MessageProxy::start()
{
  server_.start();
  LOG_INFO << "MessageProxy started on " << server_.ipPort();
}

void MessageProxy::onClientConnection(const TcpConnectionPtr& conn)
{
  if (conn->connected())
  {
    LOG_INFO << "Client connected: " << conn->peerAddress().toIpPort();
    
    // 创建新的订阅者
    Subscriber subscriber;
    subscriber.conn = conn;
    
    // 添加到订阅者映射
    { 
      MutexLockGuard lock(subscriberMutex_);
      subscribers_[conn->name()] = subscriber;
    }
  }
  else
  {
    LOG_INFO << "Client disconnected: " << conn->peerAddress().toIpPort();
    
    // 从订阅者映射中移除
    { 
      MutexLockGuard lock(subscriberMutex_);
      subscribers_.erase(conn->name());
    }
    
    // 从所有主题的订阅者列表中移除
    { 
      MutexLockGuard lock(topicSubscriberMutex_);
      for (auto& topicEntry : topicSubscribers_)
      {
        topicEntry.second.erase(conn->name());
      }
    }
  }
}

void MessageProxy::onClientMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp time)
{
  // 解析消息
  while (buf->readableBytes() > 0)
  {
    // 查找换行符作为消息分隔符
    const char* newline = buf->findCRLF();
    if (newline)
    {
      // 提取消息内容
      string msg(buf->peek(), newline);
      buf->retrieveUntil(newline + 2); // 跳过CRLF
      
      // 解析消息类型
      size_t typeEnd = msg.find('|');
      if (typeEnd != string::npos)
      {
        string type = msg.substr(0, typeEnd);
        
        if (type == "PUBLISH")
        {
          // 解析发布消息：PUBLISH|主题|内容
          size_t topicEnd = msg.find('|', typeEnd + 1);
          if (topicEnd != string::npos)
          {
            string topic = msg.substr(typeEnd + 1, topicEnd - typeEnd - 1);
            string content = msg.substr(topicEnd + 1);
            
            Message message;
            message.id = generateMessageId();
            message.topic = topic;
            message.content = content;
            message.timestamp = time;
            
            handlePublishMessage(conn, message);
          }
        }
        else if (type == "SUBSCRIBE")
        {
          // 解析订阅请求：SUBSCRIBE|主题
          string topic = msg.substr(typeEnd + 1);
          handleSubscribeRequest(conn, topic);
        }
        else if (type == "UNSUBSCRIBE")
        {
          // 解析取消订阅请求：UNSUBSCRIBE|主题
          string topic = msg.substr(typeEnd + 1);
          handleUnsubscribeRequest(conn, topic);
        }
        else
        {
          LOG_WARN << "Unknown message type: " << type;
        }
      }
    }
    else
    {
      // 消息不完整，等待更多数据
      break;
    }
  }
}

void MessageProxy::handlePublishMessage(const TcpConnectionPtr& conn, const Message& msg)
{
  LOG_INFO << "Received publish message: id=" << msg.id 
           << ", topic=" << msg.topic 
           << ", content size=" << msg.content.size();
  
  // 缓存消息
  cacheMessage(msg);
  
  // 转发消息给订阅者
  forwardMessageToSubscribers(msg);
}

void MessageProxy::handleSubscribeRequest(const TcpConnectionPtr& conn, const std::string& topic)
{
  LOG_INFO << "Received subscribe request: client=" << conn->name() 
           << ", topic=" << topic;
  
  // 添加到主题订阅者映射
  { 
    MutexLockGuard lock(topicSubscriberMutex_);
    topicSubscribers_[topic].insert(conn->name());
  }
  
  // 更新订阅者的主题列表
  { 
    MutexLockGuard lock(subscriberMutex_);
    auto it = subscribers_.find(conn->name());
    if (it != subscribers_.end())
    {
      it->second.topics.insert(topic);
    }
  }
  
  // 重发缓存的消息给新订阅者
  resendCachedMessages(conn);
}

void MessageProxy::handleUnsubscribeRequest(const TcpConnectionPtr& conn, const std::string& topic)
{
  LOG_INFO << "Received unsubscribe request: client=" << conn->name() 
           << ", topic=" << topic;
  
  // 从主题订阅者映射中移除
  { 
    MutexLockGuard lock(topicSubscriberMutex_);
    auto it = topicSubscribers_.find(topic);
    if (it != topicSubscribers_.end())
    {
      it->second.erase(conn->name());
      // 如果主题没有订阅者了，移除该主题
      if (it->second.empty())
      {
        topicSubscribers_.erase(it);
      }
    }
  }
  
  // 更新订阅者的主题列表
  { 
    MutexLockGuard lock(subscriberMutex_);
    auto it = subscribers_.find(conn->name());
    if (it != subscribers_.end())
    {
      it->second.topics.erase(topic);
    }
  }
}

void MessageProxy::forwardMessageToSubscribers(const Message& msg)
{
  // 获取该主题的所有订阅者
  std::set<std::string> subscriberIds;
  { 
    MutexLockGuard lock(topicSubscriberMutex_);
    auto it = topicSubscribers_.find(msg.topic);
    if (it != topicSubscribers_.end())
    {
      subscriberIds = it->second;
    }
  }
  
  // 构造转发的消息格式：MESSAGE|ID|主题|内容
  std::ostringstream oss;
  oss << "MESSAGE|" << msg.id << "|" << msg.topic << "|" << msg.content;
  std::string forwardMsg = oss.str() + "\r\n";
  
  // 转发消息给每个订阅者
  { 
    MutexLockGuard lock(subscriberMutex_);
    for (const auto& subscriberId : subscriberIds)
    {
      auto it = subscribers_.find(subscriberId);
      if (it != subscribers_.end() && it->second.conn->connected())
      {
        it->second.conn->send(forwardMsg);
      }
    }
  }
  
  LOG_INFO << "Forwarded message to " << subscriberIds.size() << " subscribers: id=" << msg.id;
}

void MessageProxy::cacheMessage(const Message& msg)
{
  MutexLockGuard lock(messageCacheMutex_);
  
  // 获取该主题的消息缓存队列
  auto it = messageCache_.find(msg.topic);
  if (it == messageCache_.end())
  {
    // 如果主题不存在，创建新的缓存队列
    messageCache_[msg.topic] = std::queue<Message>();
    it = messageCache_.find(msg.topic);
  }
  
  // 添加消息到缓存队列
  it->second.push(msg);
  
  // 如果缓存队列超过最大限制，移除最旧的消息
  while (it->second.size() > kMaxCacheMessages)
  {
    it->second.pop();
  }
  
  LOG_DEBUG << "Cached message: topic=" << msg.topic 
            << ", cache size=" << it->second.size();
}

void MessageProxy::resendCachedMessages(const TcpConnectionPtr& conn)
{
  // 获取订阅者的所有主题
  std::set<std::string> topics;
  { 
    MutexLockGuard lock(subscriberMutex_);
    auto it = subscribers_.find(conn->name());
    if (it != subscribers_.end())
    {
      topics = it->second.topics;
    }
  }
  
  // 重发每个主题的缓存消息
  MutexLockGuard lock(messageCacheMutex_);
  for (const auto& topic : topics)
  {
    auto it = messageCache_.find(topic);
    if (it != messageCache_.end())
    {
      // 遍历缓存队列，重发所有消息
      std::queue<Message> tempQueue = it->second; // 复制队列，避免阻塞
      while (!tempQueue.empty())
      {
        const Message& msg = tempQueue.front();
        
        // 构造重发的消息格式：MESSAGE|ID|主题|内容
        std::ostringstream oss;
        oss << "MESSAGE|" << msg.id << "|" << msg.topic << "|" << msg.content;
        std::string resendMsg = oss.str() + "\r\n";
        
        conn->send(resendMsg);
        
        tempQueue.pop();
      }
      
      LOG_INFO << "Resent " << it->second.size() << " cached messages to client: " << conn->name() 
               << ", topic=" << topic;
    }
  }
}

std::string MessageProxy::generateMessageId()
{
  // 生成唯一消息ID：时间戳 + 计数器
  int64_t timestamp = Timestamp::now().microSecondsSinceEpoch();
  int64_t counter = messageIdCounter_.incrementAndGet();
  
  std::ostringstream oss;
  oss << timestamp << "-" << counter;
  
  return oss.str();
}
