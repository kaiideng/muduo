// Copyright 2023, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include "HeartbeatDetector.h"
#include "muduo/base/Logging.h"
#include "muduo/net/InetAddress.h"
#include "muduo/net/TcpClient.h"
#include <boost/bind/bind.hpp>

using namespace muduo;
using namespace muduo::net;

namespace service_registry
{

HeartbeatDetector::HeartbeatDetector(EventLoop* loop, double heartbeatInterval, int maxRetryCount)
    : loop_(CHECK_NOTNULL(loop)),
      heartbeatInterval_(heartbeatInterval),
      maxRetryCount_(maxRetryCount),
      timerId_(loop_->runEvery(heartbeatInterval_, boost::bind(&HeartbeatDetector::onTimer, this)))
{
    LOG_INFO << "HeartbeatDetector created with interval " << heartbeatInterval_ << "s, max retry " << maxRetryCount_;
}

HeartbeatDetector::~HeartbeatDetector()
{
    loop_->cancel(timerId_);
    LOG_INFO << "HeartbeatDetector destroyed";
}

void HeartbeatDetector::addServiceNode(const ServiceNodePtr& node)
{
    loop_->runInLoop(boost::bind(&HeartbeatDetector::addServiceNodeInLoop, this, node));
}

void HeartbeatDetector::addServiceNodeInLoop(const ServiceNodePtr& node)
{
    loop_->assertInLoopThread();
    const InetAddress& address = node->address();
    MutexLockGuard lock(mutex_);
    if (nodeMap_.find(address) == nodeMap_.end())
    {
        TcpClientPtr client(new TcpClient(loop_, address, "HeartbeatClient-" + address.toIpPort()));
        client->setConnectionCallback(boost::bind(&HeartbeatDetector::onConnection, this, _1));
        client->setMessageCallback(boost::bind(&HeartbeatDetector::onMessage, this, _1, _2, _3));
        client->setWriteCompleteCallback(boost::bind(&HeartbeatDetector::onWriteComplete, this, _1));
        client->enableRetry();
        
        std::shared_ptr<NodeContext> context(new NodeContext(node, client));
        nodeMap_[address] = context;
        
        client->connect();
        LOG_INFO << "Added service node " << node->serviceName() << " at " << address.toIpPort();
    }
    else
    {
        LOG_WARN << "Service node at " << address.toIpPort() << " already exists";
    }
}

void HeartbeatDetector::removeServiceNode(const InetAddress& address)
{
    loop_->runInLoop(boost::bind(&HeartbeatDetector::removeServiceNodeInLoop, this, address));
}

void HeartbeatDetector::removeServiceNodeInLoop(const InetAddress& address)
{
    loop_->assertInLoopThread();
    MutexLockGuard lock(mutex_);
    auto it = nodeMap_.find(address);
    if (it != nodeMap_.end())
    {
        LOG_INFO << "Removing service node " << it->second->node->serviceName() << " at " << address.toIpPort();
        it->second->client->stop();
        nodeMap_.erase(it);
    }
    else
    {
        LOG_WARN << "Service node at " << address.toIpPort() << " not found";
    }
}

void HeartbeatDetector::onTimer()
{
    loop_->assertInLoopThread();
    LOG_DEBUG << "Heartbeat timer triggered, checking " << nodeMap_.size() << " nodes";
    
    MutexLockGuard lock(mutex_);
    Timestamp now = Timestamp::now();
    
    for (auto& pair : nodeMap_)
    {
        auto& context = pair.second;
        
        if (context->waitingForResponse)
        {
            double elapsed = timeDifference(now, context->lastSendTime);
            if (elapsed > heartbeatInterval_)
            {
                context->retryCount++;
                LOG_WARN << "Heartbeat timeout for node " << context->node->serviceName() << " at " << context->node->address().toIpPort()
                         << ", retry count: " << context->retryCount;
                
                if (context->retryCount >= maxRetryCount_)
                {
                    updateNodeStatus(context->node, NodeStatus::kUnhealthy);
                }
                else
                {
                    sendHeartbeat(context);
                }
            }
        }
        else
        {
            sendHeartbeat(context);
        }
    }
}

void HeartbeatDetector::sendHeartbeat(const std::shared_ptr<NodeContext>& context)
{
    const TcpConnectionPtr& conn = context->client->connection();
    if (conn && conn->connected())
    {
        // Send a simple heartbeat message
        conn->send("HEARTBEAT\r\n");
        context->lastSendTime = Timestamp::now();
        context->waitingForResponse = true;
        LOG_DEBUG << "Sent heartbeat to node " << context->node->serviceName() << " at " << context->node->address().toIpPort();
    }
    else
    {
        LOG_WARN << "Cannot send heartbeat to node " << context->node->serviceName() << " at " << context->node->address().toIpPort()
                 << ", connection not established";
        context->retryCount++;
        if (context->retryCount >= maxRetryCount_)
        {
            updateNodeStatus(context->node, NodeStatus::kOffline);
        }
    }
}

void HeartbeatDetector::onConnection(const TcpConnectionPtr& conn)
{
    loop_->assertInLoopThread();
    const InetAddress& address = conn->peerAddress();
    
    MutexLockGuard lock(mutex_);
    auto it = nodeMap_.find(address);
    if (it == nodeMap_.end())
    {
        LOG_WARN << "Unknown connection from " << address.toIpPort();
        conn->shutdown();
        return;
    }
    
    auto& context = it->second;
    
    if (conn->connected())
    {
        LOG_INFO << "Connected to node " << context->node->serviceName() << " at " << address.toIpPort();
        context->retryCount = 0;
        updateNodeStatus(context->node, NodeStatus::kOnline);
        // Send initial heartbeat
        sendHeartbeat(context);
    }
    else
    {
        LOG_INFO << "Disconnected from node " << context->node->serviceName() << " at " << address.toIpPort();
        context->waitingForResponse = false;
        context->retryCount++;
        if (context->retryCount >= maxRetryCount_)
        {
            updateNodeStatus(context->node, NodeStatus::kOffline);
        }
    }
}

void HeartbeatDetector::onMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp time)
{
    loop_->assertInLoopThread();
    const InetAddress& address = conn->peerAddress();
    
    MutexLockGuard lock(mutex_);
    auto it = nodeMap_.find(address);
    if (it == nodeMap_.end())
    {
        LOG_WARN << "Received message from unknown node " << address.toIpPort();
        return;
    }
    
    auto& context = it->second;
    
    // Read all available data
    string message = buf->retrieveAllAsString();
    LOG_DEBUG << "Received message from node " << context->node->serviceName() << " at " << address.toIpPort()
              << ": " << message;
    
    // Check if it's a heartbeat response
    if (message.find("HEARTBEAT_RESPONSE") != string::npos)
    {
        context->waitingForResponse = false;
        context->retryCount = 0;
        context->node->updateHeartbeatTime();
        updateNodeStatus(context->node, NodeStatus::kOnline);
        LOG_DEBUG << "Heartbeat response received from node " << context->node->serviceName() << " at " << address.toIpPort();
    }
    else
    {
        LOG_WARN << "Received unknown message from node " << context->node->serviceName() << " at " << address.toIpPort();
    }
}

void HeartbeatDetector::onWriteComplete(const TcpConnectionPtr& conn)
{
    LOG_DEBUG << "Write complete for connection " << conn->name();
}

void HeartbeatDetector::updateNodeStatus(const ServiceNodePtr& node, NodeStatus newStatus)
{
    NodeStatus oldStatus = node->status();
    if (oldStatus != newStatus)
    {
        node->setStatus(newStatus);
        LOG_INFO << "Node status changed: " << node->serviceName() << " at " << node->address().toIpPort()
                 << ", old status: " << NodeStatusToString(oldStatus)
                 << ", new status: " << NodeStatusToString(newStatus);
        
        if (statusChangeCallback_)
        {
            statusChangeCallback_(node, oldStatus, newStatus);
        }
    }
}

} // namespace service_registry
