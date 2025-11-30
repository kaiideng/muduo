// Copyright 2024, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include "ServiceRegistry.h"
#include "muduo/base/Logging.h"
#include "muduo/net/Endian.h"

using namespace muduo;
using namespace muduo::net;

ServiceRegistry::ServiceRegistry(EventLoop* loop, const InetAddress& listenAddr)
  : loop_(loop),
    server_(loop, listenAddr, "ServiceRegistry"),
    heartbeatInterval_(5.0),
    nodeTimeout_(15.0)
{
  server_.setConnectionCallback(
      std::bind(&ServiceRegistry::onConnection, this, _1));
  server_.setMessageCallback(
      std::bind(&ServiceRegistry::onMessage, this, _1, _2, _3));
}

ServiceRegistry::~ServiceRegistry()
{
  if (heartbeatTimerId_.valid())
  {
    loop_->cancel(heartbeatTimerId_);
  }
}

void ServiceRegistry::start()
{
  server_.start();
  // 启动心跳定时器
  heartbeatTimerId_ = loop_->runEvery(heartbeatInterval_,
      std::bind(&ServiceRegistry::onHeartbeatTimer, this));
  LOG_INFO << "ServiceRegistry started on " << server_.ipPort();
}

void ServiceRegistry::stop()
{
  if (heartbeatTimerId_.valid())
  {
    loop_->cancel(heartbeatTimerId_);
  }
  server_.stop();
  LOG_INFO << "ServiceRegistry stopped";
}

void ServiceRegistry::registerNode(const std::string& nodeId, const InetAddress& address)
{
  MutexLockGuard lock(mutex_);
  auto it = nodes_.find(nodeId);
  if (it != nodes_.end())
  {
    LOG_WARN << "Node already registered: " << nodeId;
    return;
  }

  ServiceNode node;
  node.address = address;
  node.isAlive = false;
  node.lastHeartbeat = Timestamp::now();
  nodes_[nodeId] = node;

  LOG_INFO << "Node registered: " << nodeId << " at " << address.toIpPort();
}

void ServiceRegistry::unregisterNode(const std::string& nodeId)
{
  MutexLockGuard lock(mutex_);
  auto it = nodes_.find(nodeId);
  if (it == nodes_.end())
  {
    LOG_WARN << "Node not found: " << nodeId;
    return;
  }

  nodes_.erase(it);
  auto connIt = nodeConnections_.find(nodeId);
  if (connIt != nodeConnections_.end())
  {
    connIt->second->shutdown();
    nodeConnections_.erase(connIt);
  }

  LOG_INFO << "Node unregistered: " << nodeId;
}

std::unordered_map<std::string, bool> ServiceRegistry::batchQueryNodes(const std::vector<std::string>& nodeIds)
{
  MutexLockGuard lock(mutex_);
  std::unordered_map<std::string, bool> result;
  for (const auto& nodeId : nodeIds)
  {
    auto it = nodes_.find(nodeId);
    if (it != nodes_.end())
    {
      result[nodeId] = it->second.isAlive;
    }
    else
    {
      result[nodeId] = false;
    }
  }
  return result;
}

void ServiceRegistry::setNodeChangeCallback(NodeChangeCallback cb)
{
  nodeChangeCallback_ = std::move(cb);
}

void ServiceRegistry::onConnection(const TcpConnectionPtr& conn)
{
  if (conn->connected())
  {
    LOG_INFO << "New connection from " << conn->peerAddress().toIpPort();
    // 等待节点发送注册信息
  }
  else
  {
    LOG_INFO << "Connection closed: " << conn->peerAddress().toIpPort();
    // 查找并标记对应的节点为离线
    MutexLockGuard lock(mutex_);
    for (auto it = nodeConnections_.begin(); it != nodeConnections_.end(); ++it)
    {
      if (it->second == conn)
      {
        std::string nodeId = it->first;
        auto nodeIt = nodes_.find(nodeId);
        if (nodeIt != nodes_.end() && nodeIt->second.isAlive)
        {
          nodeIt->second.isAlive = false;
          nodeStateChanged(nodeId, false);
        }
        nodeConnections_.erase(it);
        break;
      }
    }
  }
}

void ServiceRegistry::onMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp receiveTime)
{
  while (buf->readableBytes() >= sizeof(int32_t))
  {
    int32_t messageType = buf->peekInt32();
    switch (messageType)
    {
      case 1: // 注册消息
      {
        if (buf->readableBytes() >= sizeof(int32_t) + 16) // 消息类型 + 节点ID长度(16字节)
        {
          buf->retrieveInt32();
          char nodeId[17];
          buf->retrieve(nodeId, 16);
          nodeId[16] = '\0';

          MutexLockGuard lock(mutex_);
          auto it = nodes_.find(nodeId);
          if (it != nodes_.end())
          {
            nodeConnections_[nodeId] = conn;
            it->second.isAlive = true;
            it->second.lastHeartbeat = receiveTime;
            nodeStateChanged(nodeId, true);
            LOG_INFO << "Node connected: " << nodeId;
          }
          else
          {
            LOG_WARN << "Unknown node: " << nodeId;
            conn->shutdown();
          }
        }
        else
        {
          return; // 消息不完整，等待后续数据
        }
        break;
      }
      case 2: // 心跳响应
      {
        if (buf->readableBytes() >= sizeof(int32_t) + 16)
        {
          buf->retrieveInt32();
          char nodeId[17];
          buf->retrieve(nodeId, 16);
          nodeId[16] = '\0';

          handleHeartbeatResponse(nodeId);
        }
        else
        {
          return; // 消息不完整，等待后续数据
        }
        break;
      }
      default:
      {
        LOG_ERROR << "Unknown message type: " << messageType;
        conn->shutdown();
        return;
      }
    }
  }
}

void ServiceRegistry::onHeartbeatTimer()
{
  MutexLockGuard lock(mutex_);
  Timestamp now = Timestamp::now();
  for (auto& pair : nodes_)
  {
    const std::string& nodeId = pair.first;
    ServiceNode& node = pair.second;

    // 检查节点是否超时
    if (node.isAlive && timeDifference(now, node.lastHeartbeat) > nodeTimeout_)
    {
      LOG_WARN << "Node timeout: " << nodeId;
      node.isAlive = false;
      nodeStateChanged(nodeId, false);
    }

    // 发送心跳包
    if (node.isAlive)
    {
      sendHeartbeat(nodeId);
    }
  }
}

void ServiceRegistry::sendHeartbeat(const std::string& nodeId)
{
  MutexLockGuard lock(mutex_);
  auto connIt = nodeConnections_.find(nodeId);
  if (connIt != nodeConnections_.end())
  {
    TcpConnectionPtr conn = connIt->second;
    if (conn->connected())
    {
      int32_t messageType = 2; // 心跳请求
      conn->send(&messageType, sizeof(messageType));
      conn->send(nodeId.data(), 16);
    }
  }
}

void ServiceRegistry::handleHeartbeatResponse(const std::string& nodeId)
{
  MutexLockGuard lock(mutex_);
  auto it = nodes_.find(nodeId);
  if (it != nodes_.end())
  {
    it->second.lastHeartbeat = Timestamp::now();
    if (!it->second.isAlive)
    {
      it->second.isAlive = true;
      nodeStateChanged(nodeId, true);
      LOG_INFO << "Node recovered: " << nodeId;
    }
  }
}

void ServiceRegistry::nodeStateChanged(const std::string& nodeId, bool isAlive)
{
  if (nodeChangeCallback_)
  {
    loop_->queueInLoop(std::bind(nodeChangeCallback_, nodeId, isAlive));
  }
}
