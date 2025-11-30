// Copyright 2023, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#ifndef SERVICE_REGISTRY_HEARTBEATDETECTOR_H
#define SERVICE_REGISTRY_HEARTBEATDETECTOR_H

#include "muduo/net/TcpClient.h"
#include "muduo/net/EventLoop.h"
#include "muduo/base/TimerId.h"
#include "ServiceNode.h"
#include <map>
#include <functional>

namespace service_registry
{

class HeartbeatDetector : muduo::noncopyable
{
public:
    typedef std::function<void(const ServiceNodePtr& node, NodeStatus oldStatus, NodeStatus newStatus)> StatusChangeCallback;

    HeartbeatDetector(muduo::net::EventLoop* loop, double heartbeatInterval = 3.0, int maxRetryCount = 3);
    ~HeartbeatDetector();

    void addServiceNode(const ServiceNodePtr& node);
    void removeServiceNode(const muduo::net::InetAddress& address);
    void setStatusChangeCallback(StatusChangeCallback cb) { statusChangeCallback_ = std::move(cb); }

private:
    struct NodeContext
    {
        ServiceNodePtr node;
        muduo::net::TcpClientPtr client;
        int retryCount;
        muduo::Timestamp lastSendTime;
        bool waitingForResponse;

        NodeContext(const ServiceNodePtr& n, muduo::net::TcpClientPtr c)
            : node(n),
              client(c),
              retryCount(0),
              lastSendTime(muduo::Timestamp::now()),
              waitingForResponse(false)
        {}
    };

    typedef std::map<muduo::net::InetAddress, std::shared_ptr<NodeContext>> NodeMap;

    void onTimer();
    void sendHeartbeat(const std::shared_ptr<NodeContext>& context);
    void onConnection(const muduo::net::TcpConnectionPtr& conn);
    void onMessage(const muduo::net::TcpConnectionPtr& conn, muduo::net::Buffer* buf, muduo::Timestamp time);
    void onWriteComplete(const muduo::net::TcpConnectionPtr& conn);
    void updateNodeStatus(const ServiceNodePtr& node, NodeStatus newStatus);

    muduo::net::EventLoop* loop_;
    double heartbeatInterval_;
    int maxRetryCount_;
    muduo::net::TimerId timerId_;
    NodeMap nodeMap_;
    StatusChangeCallback statusChangeCallback_;
    muduo::MutexLock mutex_;
};

typedef std::shared_ptr<HeartbeatDetector> HeartbeatDetectorPtr;

} // namespace service_registry

#endif // SERVICE_REGISTRY_HEARTBEATDETECTOR_H
