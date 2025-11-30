// Copyright 2023, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#ifndef SERVICE_REGISTRY_SERVICEREGISTRY_H
#define SERVICE_REGISTRY_SERVICEREGISTRY_H

#include "HeartbeatDetector.h"
#include "ServiceNode.h"
#include <map>
#include <vector>
#include <functional>
#include <memory>

namespace service_registry
{

class ServiceRegistry : muduo::noncopyable
{
public:
    typedef std::function<void(const ServiceNodePtr& node, NodeStatus oldStatus, NodeStatus newStatus)> StatusChangeCallback;
    typedef std::function<void(const ServiceNodePtr& node)> AlarmCallback;

    ServiceRegistry(muduo::net::EventLoop* loop, double heartbeatInterval = 3.0, int maxRetryCount = 3);
    ~ServiceRegistry();

    void registerServiceNode(const muduo::string& serviceName, const muduo::net::InetAddress& address);
    void unregisterServiceNode(const muduo::net::InetAddress& address);
    
    std::vector<ServiceNodePtr> getServiceNodes(const muduo::string& serviceName) const;
    std::vector<ServiceNodePtr> getAllServiceNodes() const;
    ServiceNodePtr getServiceNode(const muduo::net::InetAddress& address) const;
    
    void setStatusChangeCallback(StatusChangeCallback cb) { statusChangeCallback_ = std::move(cb); }
    void setAlarmCallback(AlarmCallback cb) { alarmCallback_ = std::move(cb); }

private:
    void onNodeStatusChange(const ServiceNodePtr& node, NodeStatus oldStatus, NodeStatus newStatus);
    void triggerAlarm(const ServiceNodePtr& node);

    muduo::net::EventLoop* loop_;
    HeartbeatDetectorPtr heartbeatDetector_;
    
    mutable muduo::MutexLock mutex_;
    std::map<muduo::net::InetAddress, ServiceNodePtr> nodeMap_; // key: address
    std::map<muduo::string, std::vector<ServiceNodePtr>> serviceMap_; // key: service name
    
    StatusChangeCallback statusChangeCallback_;
    AlarmCallback alarmCallback_;
};

typedef std::shared_ptr<ServiceRegistry> ServiceRegistryPtr;

} // namespace service_registry

#endif // SERVICE_REGISTRY_SERVICEREGISTRY_H
