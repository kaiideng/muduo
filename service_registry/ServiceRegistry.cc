// Copyright 2023, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include "ServiceRegistry.h"
#include "muduo/base/Logging.h"
#include <boost/bind/bind.hpp>

using namespace muduo;
using namespace muduo::net;

namespace service_registry
{

ServiceRegistry::ServiceRegistry(EventLoop* loop, double heartbeatInterval, int maxRetryCount)
    : loop_(CHECK_NOTNULL(loop)),
      heartbeatDetector_(new HeartbeatDetector(loop, heartbeatInterval, maxRetryCount))
{
    heartbeatDetector_->setStatusChangeCallback(boost::bind(&ServiceRegistry::onNodeStatusChange, this, _1, _2, _3));
    LOG_INFO << "ServiceRegistry created";
}

ServiceRegistry::~ServiceRegistry()
{
    LOG_INFO << "ServiceRegistry destroyed";
}

void ServiceRegistry::registerServiceNode(const string& serviceName, const InetAddress& address)
{
    loop_->runInLoop(boost::bind(&ServiceRegistry::registerServiceNodeInLoop, this, serviceName, address));
}

void ServiceRegistry::registerServiceNodeInLoop(const string& serviceName, const InetAddress& address)
{
    loop_->assertInLoopThread();
    MutexLockGuard lock(mutex_);
    
    if (nodeMap_.find(address) != nodeMap_.end())
    {
        LOG_WARN << "Service node at " << address.toIpPort() << " already registered";
        return;
    }
    
    ServiceNodePtr node(new ServiceNode(serviceName, address));
    nodeMap_[address] = node;
    serviceMap_[serviceName].push_back(node);
    
    heartbeatDetector_->addServiceNode(node);
    
    LOG_INFO << "Registered service node " << serviceName << " at " << address.toIpPort();
}

void ServiceRegistry::unregisterServiceNode(const InetAddress& address)
{
    loop_->runInLoop(boost::bind(&ServiceRegistry::unregisterServiceNodeInLoop, this, address));
}

void ServiceRegistry::unregisterServiceNodeInLoop(const InetAddress& address)
{
    loop_->assertInLoopThread();
    MutexLockGuard lock(mutex_);
    
    auto it = nodeMap_.find(address);
    if (it == nodeMap_.end())
    {
        LOG_WARN << "Service node at " << address.toIpPort() << " not found for unregister";
        return;
    }
    
    ServiceNodePtr node = it->second;
    const string& serviceName = node->serviceName();
    
    // Remove from serviceMap_
    auto serviceIt = serviceMap_.find(serviceName);
    if (serviceIt != serviceMap_.end())
    {
        auto& nodes = serviceIt->second;
        auto nodeIt = std::find(nodes.begin(), nodes.end(), node);
        if (nodeIt != nodes.end())
        {
            nodes.erase(nodeIt);
        }
        if (nodes.empty())
        {
            serviceMap_.erase(serviceIt);
        }
    }
    
    // Remove from nodeMap_
    nodeMap_.erase(it);
    
    // Remove from heartbeat detector
    heartbeatDetector_->removeServiceNode(address);
    
    LOG_INFO << "Unregistered service node " << serviceName << " at " << address.toIpPort();
}

std::vector<ServiceNodePtr> ServiceRegistry::getServiceNodes(const string& serviceName) const
{
    MutexLockGuard lock(mutex_);
    auto it = serviceMap_.find(serviceName);
    if (it != serviceMap_.end())
    {
        return it->second;
    }
    return std::vector<ServiceNodePtr>();
}

std::vector<ServiceNodePtr> ServiceRegistry::getAllServiceNodes() const
{
    MutexLockGuard lock(mutex_);
    std::vector<ServiceNodePtr> nodes;
    for (auto& pair : nodeMap_)
    {
        nodes.push_back(pair.second);
    }
    return nodes;
}

ServiceNodePtr ServiceRegistry::getServiceNode(const InetAddress& address) const
{
    MutexLockGuard lock(mutex_);
    auto it = nodeMap_.find(address);
    if (it != nodeMap_.end())
    {
        return it->second;
    }
    return ServiceNodePtr();
}

void ServiceRegistry::onNodeStatusChange(const ServiceNodePtr& node, NodeStatus oldStatus, NodeStatus newStatus)
{
    loop_->assertInLoopThread();
    
    LOG_INFO << "Service node status changed: " << node->serviceName() << " at " << node->address().toIpPort()
             << ", old: " << NodeStatusToString(oldStatus) << ", new: " << NodeStatusToString(newStatus);
    
    // Trigger alarm for unhealthy or offline nodes
    if (newStatus == NodeStatus::kUnhealthy || newStatus == NodeStatus::kOffline)
    {
        triggerAlarm(node);
    }
    
    // Call user-defined status change callback
    if (statusChangeCallback_)
    {
        statusChangeCallback_(node, oldStatus, newStatus);
    }
}

void ServiceRegistry::triggerAlarm(const ServiceNodePtr& node)
{
    loop_->assertInLoopThread();
    
    LOG_WARN << "Triggering alarm for node " << node->serviceName() << " at " << node->address().toIpPort()
             << " with status " << NodeStatusToString(node->status());
    
    if (alarmCallback_)
    {
        alarmCallback_(node);
    }
}

} // namespace service_registry
