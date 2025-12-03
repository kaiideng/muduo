// Copyright 2023, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#ifndef GATEWAY_CLUSTERMANAGER_H
#define GATEWAY_CLUSTERMANAGER_H

#include <muduo/base/Mutex.h>
#include <muduo/net/TcpClient.h>
#include <muduo/net/InetAddress.h>
#include <unordered_map>
#include <string>
#include <memory>
#include <functional>

namespace gateway
{

class ClusterManager : noncopyable
{
private:
    typedef std::shared_ptr<muduo::net::TcpClient> TcpClientPtr;
    typedef std::function<void(const std::string& nodeId, const std::string& data)> MessageCallback;

    struct ClusterNode
    {
        std::string nodeId;
        muduo::net::InetAddress address;
        TcpClientPtr client;
        bool connected;
        int64_t lastHeartbeatTime;

        ClusterNode(const std::string& id, const muduo::net::InetAddress& addr)
            : nodeId(id), address(addr), connected(false), lastHeartbeatTime(0) {}
    };

    typedef std::unordered_map<std::string, ClusterNode> NodeMap;

public:
    ClusterManager(muduo::net::EventLoop* loop, const MessageCallback& messageCallback);
    ~ClusterManager();

    // 添加集群节点
    void addNode(const std::string& nodeId, const muduo::net::InetAddress& address);

    // 移除集群节点
    void removeNode(const std::string& nodeId);

    // 获取所有节点
    std::vector<std::string> getAllNodes() const;

    // 检查节点是否存在
    bool hasNode(const std::string& nodeId) const;

    // 检查节点是否连接
    bool isNodeConnected(const std::string& nodeId) const;

    // 发送消息到节点
    bool sendMessageToNode(const std::string& nodeId, const std::string& data);

    // 获取节点负载信息
    int getNodeLoad(const std::string& nodeId) const;

    // 选择最优节点（基于负载均衡）
    std::string selectBestNode() const;

private:
    void onConnection(const muduo::net::TcpConnectionPtr& conn);
    void onMessage(const muduo::net::TcpConnectionPtr& conn, muduo::net::Buffer* buf, muduo::Timestamp time);
    void onWriteComplete(const muduo::net::TcpConnectionPtr& conn);
    void onHeartbeatTimeout();

    // 发送心跳消息
    void sendHeartbeat(const std::string& nodeId);

    // 处理节点心跳响应
    void handleHeartbeatResponse(const std::string& nodeId, const std::string& data);

    muduo::net::EventLoop* loop_;
    MessageCallback messageCallback_;
    mutable MutexLock mutex_;
    NodeMap nodes_ GUARDED_BY(mutex_);
    muduo::net::TimerId heartbeatTimerId_;
    const int heartbeatInterval_;  // 心跳间隔（毫秒）
    const int heartbeatTimeout_;   // 心跳超时时间（毫秒）
};

} // namespace gateway

#endif // GATEWAY_CLUSTERMANAGER_H
