// Copyright 2023, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#ifndef SERVICE_REGISTRY_SERVICENODE_H
#define SERVICE_REGISTRY_SERVICENODE_H

#include "muduo/base/Types.h"
#include "muduo/net/InetAddress.h"
#include "muduo/base/Timestamp.h"

namespace service_registry
{

enum class NodeStatus
{
    kUnknown,
    kOnline,
    kOffline,
    kUnhealthy
};

class ServiceNode
{
public:
    ServiceNode(const muduo::string& serviceName, const muduo::net::InetAddress& address)
        : serviceName_(serviceName),
          address_(address),
          status_(NodeStatus::kUnknown),
          lastHeartbeatTime_(muduo::Timestamp::now())
    {}

    const muduo::string& serviceName() const { return serviceName_; }
    const muduo::net::InetAddress& address() const { return address_; }
    NodeStatus status() const { return status_; }
    muduo::Timestamp lastHeartbeatTime() const { return lastHeartbeatTime_; }

    void setStatus(NodeStatus status)
    {
        if (status_ != status)
        {
            status_ = status;
            statusChangeTime_ = muduo::Timestamp::now();
        }
    }

    void updateHeartbeatTime()
    {
        lastHeartbeatTime_ = muduo::Timestamp::now();
    }

    muduo::Timestamp statusChangeTime() const { return statusChangeTime_; }

private:
    muduo::string serviceName_;
    muduo::net::InetAddress address_;
    NodeStatus status_;
    muduo::Timestamp lastHeartbeatTime_;
    muduo::Timestamp statusChangeTime_;
};

typedef std::shared_ptr<ServiceNode> ServiceNodePtr;

extern const muduo::string NodeStatusToString(NodeStatus status);

} // namespace service_registry

#endif // SERVICE_REGISTRY_SERVICENODE_H
