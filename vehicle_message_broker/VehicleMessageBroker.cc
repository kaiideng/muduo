// Copyright (c) 2024 Vehicle Message Broker Project
// Use of this source code is governed by a BSD-style license

#include "VehicleMessageBroker.h"
#include "muduo/base/Logging.h"
#include "muduo/net/Buffer.h"
#include "muduo/net/EventLoop.h"
#include "muduo/net/InetAddress.h"
#include <iostream>

using namespace muduo;
using namespace muduo::net;

VehicleMessageBroker::VehicleMessageBroker(EventLoop* loop,
                                             const InetAddress& listenAddr,
                                             const string& nameArg)
  : server_(loop, listenAddr, nameArg)
{
  // 设置服务器回调
  server_.setConnectionCallback(
      std::bind(&VehicleMessageBroker::onConnection, this, _1));
  
  server_.setMessageCallback(
      std::bind(&VehicleMessageBroker::onMessage, this, _1, _2, _3));
  
  server_.setWriteCompleteCallback(
      std::bind(&VehicleMessageBroker::onWriteComplete, this, _1));
  
  // 初始化消息优先级调度器
  scheduler_.reset(new MessagePriorityScheduler(loop, 
      std::bind(&VehicleMessageBroker::sendMessageInternal, this, _1, _2)));
  
  // 初始化智能路由模块
  smartRouter_.reset(new SmartRouter());
  smartRouter_->setSendMessageCallback(
      std::bind(&VehicleMessageBroker::sendMessage, this, _1, _2, _3));
  
  // 初始化消息压缩模块
  messageCompressor_.reset(new MessageCompressor());
  
  // 初始化消息补发模块
  messageResender_.reset(new MessageResender());
  messageResender_->setSendMessageCallback(
      std::bind(&VehicleMessageBroker::sendMessage, this, _1, _2, _3));
  
  // 初始化Web API服务器
  webApiServer_ = nullptr;
}

VehicleMessageBroker::~VehicleMessageBroker()
{
  LOG_INFO << "VehicleMessageBroker::~VehicleMessageBroker";
}

// 内部消息发送函数
void VehicleMessageBroker::sendMessageInternal(const string& terminalId, const string& message)
{
  LOG_INFO << "Sending message to terminal: " << terminalId << ", original message size: " << message.size();
  
  // 压缩消息
  string compressedMessage;
  if (compressMessage(message, compressedMessage))
  {
    LOG_DEBUG << "Message compressed: " << message.size() << " bytes -> " << compressedMessage.size() << " bytes";
  }
  else
  {
    LOG_ERROR << "Failed to compress message, using original message";
    compressedMessage = message;
  }
  
  // 找到终端连接并发送消息
  auto it = terminalConnections_.find(terminalId);
  if (it != terminalConnections_.end())
  {
    if (it->second->connected())
    {
      it->second->send(compressedMessage);
    }
    else
    {
      LOG_WARN << "Terminal connection not active: " << terminalId << ", adding to pending messages";
      
      // 终端连接未激活，将消息添加到待发送队列
      if (messageResender_)
      {
        messageResender_->addPendingMessage(terminalId, compressedMessage, 0);  // 暂时使用默认优先级
      }
    }
  }
  else
  {
    LOG_WARN << "Terminal not found: " << terminalId << ", adding to pending messages";
    
    // 终端未找到，将消息添加到待发送队列
    if (messageResender_)
    {
      messageResender_->addPendingMessage(terminalId, compressedMessage, 0);  // 暂时使用默认优先级
    }
  }
}
void VehicleMessageBroker::start()
{
  LOG_INFO << "VehicleMessageBroker::start";
  server_.start();
  scheduler_->start();
}

void VehicleMessageBroker::setThreadNum(int numThreads)
{
  server_.setThreadNum(numThreads);
}

void VehicleMessageBroker::terminalOnline(const string& terminalId, const VehiclePosition& position)
{
  // 这里需要实现终端上线逻辑
  // 暂时使用日志代替
  LOG_INFO << "Terminal online: " << terminalId 
           << " Latitude: " << position.latitude 
           << " Longitude: " << position.longitude 
           << " NodeId: " << position.nodeId;
  
  // 更新终端状态
  TerminalStatus status;
  status.online = true;
  status.position = position;
  status.lastHeartbeat = time(nullptr);
  
  terminalStatus_[terminalId] = status;
  onlineCount_.increment();
}

void VehicleMessageBroker::terminalOffline(const string& terminalId)
{
  LOG_INFO << "Terminal offline: " << terminalId;
  
  auto it = terminalStatus_.find(terminalId);
  if (it != terminalStatus_.end())
  {
    it->second.online = false;
    onlineCount_.decrement();
  }
}

void VehicleMessageBroker::updateTerminalPosition(const string& terminalId, const VehiclePosition& position)
{
  auto it = terminalStatus_.find(terminalId);
  if (it != terminalStatus_.end())
  {
    it->second.position = position;
    it->second.lastHeartbeat = time(nullptr);
    
    LOG_DEBUG << "Updated position for terminal: " << terminalId 
              << " Latitude: " << position.latitude 
              << " Longitude: " << position.longitude 
              << " NodeId: " << position.nodeId;
  }
}

void VehicleMessageBroker::sendMessage(const string& terminalId, 
                                         const string& message, 
                                         MessagePriority priority)
{
  LOG_INFO << "Sending message to terminal: " << terminalId 
           << " Priority: " << priority 
           << " Message: " << message;
  
  // 使用智能路由模块路由消息
  smartRouter_->routeMessage(terminalId, message, priority);
}

void VehicleMessageBroker::addEdgeNode(const EdgeNode& node)
{
  if (smartRouter_)
  {
    smartRouter_->addEdgeNode(node);
  }
}

void VehicleMessageBroker::removeEdgeNode(int nodeId)
{
  if (smartRouter_)
  {
    smartRouter_->removeEdgeNode(nodeId);
  }
}

void VehicleMessageBroker::updateEdgeNode(const EdgeNode& node)
{
  if (smartRouter_)
  {
    smartRouter_->updateEdgeNode(node);
  }
}

std::vector<EdgeNode> VehicleMessageBroker::getAllEdgeNodes() const
{
  if (smartRouter_)
  {
    return smartRouter_->getAllEdgeNodes();
  }
  
  return std::vector<EdgeNode>();
}

bool VehicleMessageBroker::compressMessage(const std::string& input, std::string& output) const
{
  if (messageCompressor_)
  {
    return messageCompressor_->compress(input, output);
  }
  
  // 如果没有压缩模块，直接返回原始消息
  output = input;
  return true;
}

int VehicleMessageBroker::getPendingMessageCount(const std::string& terminalId) const
{
  if (messageResender_)
  {
    return messageResender_->getPendingMessageCount(terminalId);
  }
  
  return 0;
}

int VehicleMessageBroker::getTotalPendingMessageCount() const
{
  if (messageResender_) {
    return messageResender_->getTotalPendingMessageCount();
  }
  
  return 0;
}

void VehicleMessageBroker::startWebApiServer(int port)
{
  if (webApiServer_) {
    LOG_WARN << "Web API server already started on port " << port;
    return;
  }
  
  InetAddress listenAddr(static_cast<uint16_t>(port));
  webApiServer_ = new WebApiServer(loop(), listenAddr, this);
  webApiServer_->start();
  
  LOG_INFO << "Web API server started on port " << port;
}

bool VehicleMessageBroker::decompressMessage(const std::string& input, std::string& output) const
{
  if (messageCompressor_)
  {
    return messageCompressor_->decompress(input, output);
  }
  
  // 如果没有压缩模块，直接返回原始消息
  output = input;
  return true;
}

std::vector<int> VehicleMessageBroker::getQueueSizes() const
{
  if (scheduler_)
  {
    return scheduler_->getQueueSizes();
  }
  
  return std::vector<int>(4, 0);
}

TerminalStatus VehicleMessageBroker::getTerminalStatus(const string& terminalId) const
{
  auto it = terminalStatus_.find(terminalId);
  if (it != terminalStatus_.end())
  {
    return it->second;
  }
  
  // 返回默认离线状态
  TerminalStatus status;
  status.online = false;
  status.position = {0.0, 0.0, -1};
  status.lastHeartbeat = 0;
  
  return status;
}

int VehicleMessageBroker::getOnlineTerminalCount() const
{
  return onlineCount_.get();
}

void VehicleMessageBroker::onConnection(const TcpConnectionPtr& conn)
{
  if (conn->connected())
  {
    LOG_INFO << "New connection established: " << conn->peerAddress().toIpPort();
    
    // 这里需要实现终端ID的认证逻辑
    // 暂时假设终端ID是连接的唯一标识
    string terminalId = conn->peerAddress().toIpPort();
    terminalConnections_[terminalId] = conn;
    
    // 终端上线
    VehiclePosition defaultPosition = {0.0, 0.0, 0};
    terminalOnline(terminalId, defaultPosition);
    
    // 终端上线时，补发所有待发送消息
    if (messageResender_)
    {
      messageResender_->resendMessages(terminalId);
    }
  }
  else
  {
    LOG_INFO << "Connection closed: " << conn->peerAddress().toIpPort();
    
    // 找到并移除终端连接
    for (auto it = terminalConnections_.begin(); it != terminalConnections_.end(); ++it)
    {
      if (it->second == conn)
      {
        string terminalId = it->first;
        terminalConnections_.erase(it);
        terminalOffline(terminalId);
        break;
      }
    }
  }
}

void VehicleMessageBroker::onMessage(const TcpConnectionPtr& conn, 
                                       Buffer* buf, 
                                       Timestamp receiveTime)
{
  // 读取所有可用数据
  string compressedMessage(buf->retrieveAllAsString());
  LOG_INFO << "Received compressed message from " << conn->peerAddress().toIpPort() 
           << ": size=" << compressedMessage.size();
  
  // 解压缩消息
  string message;
  if (decompressMessage(compressedMessage, message))
  {
    LOG_DEBUG << "Message decompressed: " << compressedMessage.size() << " bytes -> " << message.size() << " bytes";
  }
  else
  {
    LOG_ERROR << "Failed to decompress message, using original message";
    message = compressedMessage;
  }
  
  LOG_INFO << "Received message from " << conn->peerAddress().toIpPort() 
           << ": " << message;
  
  // 这里需要实现消息解析和处理逻辑
  // 包括消息优先级识别、位置信息更新等
}

void VehicleMessageBroker::onWriteComplete(const TcpConnectionPtr& conn)
{
  LOG_DEBUG << "Write complete for connection: " << conn->peerAddress().toIpPort();
}

void VehicleMessageBroker::onClose(const TcpConnectionPtr& conn)
{
  LOG_INFO << "Connection closing: " << conn->peerAddress().toIpPort();
}

void VehicleMessageBroker::removeConnection(const TcpConnectionPtr& conn)
{
  server_.removeConnection(conn);
}
