// Copyright 2024, Your Name. All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#ifndef MESSAGE_GATEWAY_H
#define MESSAGE_GATEWAY_H

#include "muduo/net/TcpServer.h"
#include "muduo/net/TcpClient.h"
#include "muduo/net/EventLoop.h"
#include "muduo/base/Atomic.h"
#include "muduo/base/Mutex.h"
#include "muduo/base/Types.h"

#include <map>
#include <set>
#include <vector>
#include <string>
#include <memory>
#include <functional>

namespace muduo
{
namespace net
{

// 常量定义
const size_t kMaxFragmentSize = 65536; // 最大分片大小（64KB）

// 消息头部结构
struct MessageHeader
{
  uint32_t messageId;        // 消息ID
  uint32_t totalLength;      // 消息总长度
  uint32_t fragmentCount;    // 分片总数
  uint32_t fragmentIndex;    // 当前分片索引
  uint64_t userId;           // 用户ID
  uint32_t groupId;          // 组ID（0表示单播）
  uint32_t flags;            // 标志位
};

// 消息分片结构
struct MessageFragment
{
  MessageHeader header;
  std::string data;
};

// 完整消息结构
struct CompleteMessage
{
  uint32_t messageId;
  uint64_t userId;
  uint32_t groupId;
  std::string data;
  Timestamp timestamp;
};

// 连接上下文
struct ConnectionContext
{
  TcpConnectionPtr connection;
  uint64_t userId;
  std::set<uint32_t> groups;
  Timestamp lastActiveTime;
};

// 集群节点信息
struct ClusterNode
{
  InetAddress address;
  TcpClientPtr client;
  AtomicInt32 load;
  bool isActive;
};

// 消息重组器
class MessageReassembler : noncopyable
{
public:
  typedef std::function<void(const CompleteMessage&)> MessageCompleteCallback;

  MessageReassembler(EventLoop* loop, const MessageCompleteCallback& cb)
    : loop_(loop),
      messageCompleteCallback_(cb)
  {}

  void onFragment(const MessageFragment& fragment);
  void cleanupExpiredMessages();
  size_t getPendingMessageCount() const
  {
    MutexLockGuard lock(mutex_);
    return pendingMessages_.size();
  }

private:
  struct PendingMessage
  {
    uint32_t totalFragments;
    uint32_t receivedFragments;
    std::vector<std::string> fragments;
    Timestamp createTime;
    uint64_t userId;
    uint32_t groupId;
  };

  EventLoop* loop_;
  MessageCompleteCallback messageCompleteCallback_;
  MutexLock mutex_;
  std::map<uint32_t, PendingMessage> pendingMessages_ GUARDED_BY(mutex_);
};

// 消息路由器
class MessageRouter : noncopyable
{
public:
  typedef std::function<void(const CompleteMessage&)> MessageRouteCallback;

  MessageRouter(EventLoop* loop, const MessageRouteCallback& cb)
    : loop_(loop),
      messageRouteCallback_(cb)
  {}

  void addConnection(uint64_t userId, const TcpConnectionPtr& conn);
  void removeConnection(uint64_t userId);
  void addUserToGroup(uint64_t userId, uint32_t groupId);
  void removeUserFromGroup(uint64_t userId, uint32_t groupId);
  void routeMessage(const CompleteMessage& message);

private:
  void sendMessageToConnection(const TcpConnectionPtr& conn, const CompleteMessage& message);
  void serializeMessageFragment(const MessageFragment& fragment, Buffer* buf);

  EventLoop* loop_;
  MessageRouteCallback messageRouteCallback_;
  MutexLock mutex_;
  std::map<uint64_t, ConnectionContext> userConnections_ GUARDED_BY(mutex_);
  std::map<uint32_t, std::set<uint64_t>> groupUsers_ GUARDED_BY(mutex_);
};

// 集群管理器
class ClusterManager : noncopyable
{
public:
  typedef std::function<void(const CompleteMessage&)> ClusterMessageCallback;

  ClusterManager(EventLoop* loop, const ClusterMessageCallback& cb)
    : loop_(loop),
      clusterMessageCallback_(cb),
      reassembler_(new MessageReassembler(loop, cb))
  {}

  void addNode(const InetAddress& address);
  void removeNode(const InetAddress& address);
  void routeToCluster(const CompleteMessage& message);
  void onClusterMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp receiveTime);

private:
  EventLoop* loop_;
  ClusterMessageCallback clusterMessageCallback_;
  MutexLock mutex_;
  std::map<std::string, ClusterNode> nodes_ GUARDED_BY(mutex_);
  std::unique_ptr<MessageReassembler> reassembler_;

  void onClusterConnection(const TcpConnectionPtr& conn);
  void onClusterDisconnection(const TcpConnectionPtr& conn);
};

// 消息网关主类
class MessageGateway : noncopyable
{
public:
  MessageGateway(EventLoop* loop, const InetAddress& listenAddr);
  ~MessageGateway();

  void start();
  void addClusterNode(const InetAddress& address);

private:
  void onClientConnection(const TcpConnectionPtr& conn);
  void onClientMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp receiveTime);
  void onMessageComplete(const CompleteMessage& message);
  void onMessageRoute(const CompleteMessage& message);
  void onClusterMessage(const CompleteMessage& message);
  
  uint64_t generateUserId();
  void cleanupIdleConnections();
  void printConnectionStats();

  EventLoop* loop_;
  TcpServer clientServer_;
  std::unique_ptr<MessageReassembler> reassembler_;
  std::unique_ptr<MessageRouter> router_;
  std::unique_ptr<ClusterManager> clusterManager_;
  
  // 连接管理
  AtomicInt64 totalConnections_;
  AtomicInt64 activeConnections_;
  MutexLock connectionMutex_;
  std::map<std::string, ConnectionContext> connectionMap_ GUARDED_BY(connectionMutex_);

  // 协议解析
  bool parseMessageFragment(Buffer* buf, MessageFragment* fragment);
  void serializeMessageFragment(const MessageFragment& fragment, Buffer* buf);
};

}  // namespace net
}  // namespace muduo

#endif  // MESSAGE_GATEWAY_H