// Copyright 2023, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#ifndef GATEWAY_GATEWAY_H
#define GATEWAY_GATEWAY_H

#include <muduo/net/TcpServer.h>
#include <muduo/net/EventLoop.h>
#include <muduo/base/Atomic.h>
#include <muduo/base/Mutex.h>
#include <unordered_map>
#include <unordered_set>
#include <string>
#include <memory>
#include "Message.h"
#include "UserGroup.h"
#include "ClusterManager.h"
#include "MessageFragmenter.h"
#include "MessageReassembler.h"

namespace gateway
{

class Gateway : noncopyable
{
private:
    typedef std::shared_ptr<muduo::net::TcpConnection> TcpConnectionPtr;
    typedef std::unordered_map<std::string, TcpConnectionPtr> ConnectionMap;
    typedef std::unordered_map<int64_t, std::shared_ptr<MessageReassembler>> ReassemblerMap;

public:
    Gateway(muduo::net::EventLoop* loop, const muduo::net::InetAddress& listenAddr, const std::string& nameArg);
    ~Gateway();

    void start();
    void setThreadNum(int numThreads);

    // 用户组管理接口
    void addUserToGroup(int64_t userId, int64_t groupId);
    void removeUserFromGroup(int64_t userId, int64_t groupId);
    void removeUserFromAllGroups(int64_t userId);

    // 集群管理接口
    void addClusterNode(const std::string& nodeId, const muduo::net::InetAddress& address);
    void removeClusterNode(const std::string& nodeId);

private:
    void onConnection(const TcpConnectionPtr& conn);
    void onMessage(const TcpConnectionPtr& conn, muduo::net::Buffer* buf, muduo::Timestamp time);
    void onWriteComplete(const TcpConnectionPtr& conn);

    // 消息处理函数
    void handleRegisterUser(const TcpConnectionPtr& conn, const Message& msg);
    void handleUnregisterUser(const TcpConnectionPtr& conn, const Message& msg);
    void handleUserMessage(const TcpConnectionPtr& conn, const Message& msg);
    void handleGroupMessage(const TcpConnectionPtr& conn, const Message& msg);
    void handleFragmentAck(const TcpConnectionPtr& conn, const Message& msg);
    void handleClusterRouteMessage(const TcpConnectionPtr& conn, const Message& msg);

    // 消息发送函数
    void sendMessageToUser(int64_t userId, const Message& msg);
    void sendMessageToGroup(int64_t groupId, const Message& msg);
    void sendMessageToClusterNode(const std::string& nodeId, const Message& msg);
    void sendFragment(const TcpConnectionPtr& conn, const MessageFragment& fragment);

    // 分片传输相关
    void onFragmentTimeout(int64_t messageId, int fragmentIndex, const TcpConnectionPtr& conn);

    muduo::net::EventLoop* loop_;
    muduo::net::TcpServer server_;
    AtomicInt32 started_;

    // 连接管理
    MutexLock connectionMutex_;
    ConnectionMap connections_ GUARDED_BY(connectionMutex_);
    std::unordered_map<int64_t, std::string> userIdToConnName_ GUARDED_BY(connectionMutex_);
    std::unordered_map<std::string, int64_t> connNameToUserId_ GUARDED_BY(connectionMutex_);

    // 用户组管理
    UserGroup userGroup_;

    // 集群管理
    ClusterManager clusterManager_;

    // 消息分片器
    MessageFragmenter fragmenter_;

    // 消息重组器
    MutexLock reassemblerMutex_;
    ReassemblerMap reassemblers_ GUARDED_BY(reassemblerMutex_);

    // 分片重传定时器
    std::unordered_map<int64_t, muduo::net::TimerId> fragmentTimers_ GUARDED_BY(connectionMutex_);
};

} // namespace gateway

#endif // GATEWAY_GATEWAY_H
