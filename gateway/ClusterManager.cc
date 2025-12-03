// Copyright 2023, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include "ClusterManager.h"
#include <muduo/base/Logging.h>
#include <muduo/base/Timestamp.h>
#include <muduo/net/InetAddress.h>
#include <muduo/net/TcpClient.h>
#include <muduo/net/Buffer.h>
#include <sstream>
#include <random>
#include "Message.h"

namespace gateway
{

ClusterManager::ClusterManager(muduo::net::EventLoop* loop, const MessageCallback& messageCallback)
    : loop_(loop),
      messageCallback_(messageCallback),
      heartbeatInterval_(3000),  // 3秒
      heartbeatTimeout_(10000)   // 10秒
{
    // 启动心跳定时器
    heartbeatTimerId_ = loop_->runEvery(heartbeatInterval_ / 1000.0,
        std::bind(&ClusterManager::onHeartbeatTimeout, this));
}

ClusterManager::~ClusterManager()
{
    loop_->cancel(heartbeatTimerId_);
}

void ClusterManager::addNode(const std::string& nodeId, const muduo::net::InetAddress& address)
{
    MutexLockGuard lock(mutex_);

    auto it = nodes_.find(nodeId);
    if (it != nodes_.end())
    {
        LOG_WARN << "Cluster node " << nodeId << " already exists";
        return;
    }

    // 创建TcpClient连接到集群节点
    ClusterNode node(nodeId, address);
    node.client = std::make_shared<muduo::net::TcpClient>(loop_, address, "ClusterClient-" + nodeId);
    node.client->setConnectionCallback(std::bind(&ClusterManager::onConnection, this, std::placeholders::_1));
    node.client->setMessageCallback(std::bind(&ClusterManager::onMessage, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
    node.client->setWriteCompleteCallback(std::bind(&ClusterManager::onWriteComplete, this, std::placeholders::_1));
    node.client->enableRetry();
    node.client->connect();

    nodes_[nodeId] = std::move(node);
    LOG_INFO << "Added cluster node " << nodeId << " at " << address.toIpPort();
}

void ClusterManager::removeNode(const std::string& nodeId)
{
    MutexLockGuard lock(mutex_);

    auto it = nodes_.find(nodeId);
    if (it == nodes_.end())
    {
        LOG_WARN << "Cluster node " << nodeId << " not found";
        return;
    }

    nodes_.erase(it);
    LOG_INFO << "Removed cluster node " << nodeId;
}

std::vector<std::string> ClusterManager::getAllNodes() const
{
    MutexLockGuard lock(mutex_);

    std::vector<std::string> nodeIds;
    for (const auto& pair : nodes_)
    {
        nodeIds.push_back(pair.first);
    }

    return nodeIds;
}

bool ClusterManager::hasNode(const std::string& nodeId) const
{
    MutexLockGuard lock(mutex_);
    return nodes_.find(nodeId) != nodes_.end();
}

bool ClusterManager::isNodeConnected(const std::string& nodeId) const
{
    MutexLockGuard lock(mutex_);

    auto it = nodes_.find(nodeId);
    if (it == nodes_.end())
    {
        return false;
    }

    return it->second.connected;
}

bool ClusterManager::sendMessageToNode(const std::string& nodeId, const std::string& data)
{
    MutexLockGuard lock(mutex_);

    auto it = nodes_.find(nodeId);
    if (it == nodes_.end() || !it->second.connected)
    {
        LOG_WARN << "Cluster node " << nodeId << " not connected";
        return false;
    }

    it->second.client->send(data.data(), data.size());
    return true;
}

int ClusterManager::getNodeLoad(const std::string& nodeId) const
{
    MutexLockGuard lock(mutex_);

    auto it = nodes_.find(nodeId);
    if (it == nodes_.end())
    {
        return -1;
    }

    // 这里可以实现真实的负载计算逻辑
    // 简单起见，返回一个随机值
    static std::default_random_engine e;
    static std::uniform_int_distribution<int> dist(0, 100);
    return dist(e);
}

std::string ClusterManager::selectBestNode() const
{
    MutexLockGuard lock(mutex_);

    std::string bestNode;
    int minLoad = INT_MAX;

    for (const auto& pair : nodes_)
    {
        const ClusterNode& node = pair.second;
        if (node.connected)
        {
            int load = getNodeLoad(pair.first);
            if (load < minLoad)
            {
                minLoad = load;
                bestNode = pair.first;
            }
        }
    }

    return bestNode;
}

void ClusterManager::onConnection(const muduo::net::TcpConnectionPtr& conn)
{
    LOG_INFO << "Cluster connection " << conn->name() << " " << (conn->connected() ? "up" : "down");

    // 查找对应的节点
    std::string nodeId;
    {
        MutexLockGuard lock(mutex_);
        for (const auto& pair : nodes_)
        {
            if (pair.second.client->connection() == conn)
            {
                nodeId = pair.first;
                break;
            }
        }
    }

    if (nodeId.empty())
    {
        LOG_WARN << "Unknown cluster connection " << conn->name();
        return;
    }

    MutexLockGuard lock(mutex_);
    ClusterNode& node = nodes_[nodeId];

    if (conn->connected())
    {
        node.connected = true;
        node.lastHeartbeatTime = muduo::Timestamp::now().microSecondsSinceEpoch() / 1000;
        LOG_INFO << "Cluster node " << nodeId << " connected";

        // 发送心跳消息
        sendHeartbeat(nodeId);
    }
    else
    {
        node.connected = false;
        LOG_INFO << "Cluster node " << nodeId << " disconnected";
    }
}

void ClusterManager::onMessage(const muduo::net::TcpConnectionPtr& conn, muduo::net::Buffer* buf, muduo::Timestamp time)
{
    // 查找对应的节点
    std::string nodeId;
    {
        MutexLockGuard lock(mutex_);
        for (const auto& pair : nodes_)
        {
            if (pair.second.client->connection() == conn)
            {
                nodeId = pair.first;
                break;
            }
        }
    }

    if (nodeId.empty())
    {
        LOG_WARN << "Unknown cluster connection " << conn->name();
        return;
    }

    MutexLockGuard lock(mutex_);
    ClusterNode& node = nodes_[nodeId];
    node.lastHeartbeatTime = muduo::Timestamp::now().microSecondsSinceEpoch() / 1000;

    // 处理消息
    std::string data = buf->retrieveAllAsString();
    if (messageCallback_)
    {
        messageCallback_(nodeId, data);
    }
}

void ClusterManager::onWriteComplete(const muduo::net::TcpConnectionPtr& conn)
{
    LOG_DEBUG << "Cluster write complete for connection " << conn->name();
}

void ClusterManager::onHeartbeatTimeout()
{
    MutexLockGuard lock(mutex_);

    int64_t currentTime = muduo::Timestamp::now().microSecondsSinceEpoch() / 1000;

    for (auto& pair : nodes_)
    {
        ClusterNode& node = pair.second;
        if (node.connected)
        {
            // 检查心跳超时
            if (currentTime - node.lastHeartbeatTime > heartbeatTimeout_)
            {
                LOG_WARN << "Cluster node " << pair.first << " heartbeat timeout";
                node.connected = false;
            }
            else
            {
                // 发送心跳消息
                sendHeartbeat(pair.first);
            }
        }
    }
}

void ClusterManager::sendHeartbeat(const std::string& nodeId)
{
    MutexLockGuard lock(mutex_);

    auto it = nodes_.find(nodeId);
    if (it == nodes_.end() || !it->second.connected)
    {
        return;
    }

    // 创建心跳消息
    Message heartbeatMsg(MessageType::kHeartbeat);
    heartbeatMsg.header().messageId = muduo::Timestamp::now().microSecondsSinceEpoch();
    heartbeatMsg.setPayload("PING");

    // 序列化消息
    muduo::net::Buffer buf;
    heartbeatMsg.serialize(&buf);

    // 发送心跳
    it->second.client->send(buf.retrieveAllAsString());
}

void ClusterManager::handleHeartbeatResponse(const std::string& nodeId, const std::string& data)
{
    MutexLockGuard lock(mutex_);

    auto it = nodes_.find(nodeId);
    if (it == nodes_.end())
    {
        return;
    }

    it->second.lastHeartbeatTime = muduo::Timestamp::now().microSecondsSinceEpoch() / 1000;
}

} // namespace gateway
