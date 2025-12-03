// Copyright 2024, Your Name. All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include "MessageGateway.h"
#include "muduo/base/Logging.h"
#include "muduo/net/Buffer.h"
#include "muduo/net/Endian.h"
#include <muduo/net/sockets.h>

#include <algorithm>
#include <cstring>

using namespace muduo;
using namespace muduo::net;

// 消息头部大小
const size_t kMessageHeaderSize = sizeof(MessageHeader);
// 消息超时时间 (30秒)
const int kMessageTimeoutSeconds = 30;

// 实现MessageReassembler
void MessageReassembler::onFragment(const MessageFragment& fragment)
{
  MutexLockGuard lock(mutex_);
  
  uint32_t messageId = fragment.header.messageId;
  auto it = pendingMessages_.find(messageId);
  
  if (it == pendingMessages_.end())
  {
    // 新消息
    PendingMessage msg;
    msg.totalFragments = fragment.header.fragmentCount;
    msg.receivedFragments = 0;
    msg.fragments.resize(msg.totalFragments);
    msg.createTime = Timestamp::now();
    msg.userId = fragment.header.userId;
    msg.groupId = fragment.header.groupId;
    
    it = pendingMessages_.insert(std::make_pair(messageId, msg)).first;
  }
  
  PendingMessage& msg = it->second;
  
  // 检查分片索引是否有效
  if (fragment.header.fragmentIndex >= msg.totalFragments)
  {
    LOG_WARN << "Invalid fragment index: " << fragment.header.fragmentIndex 
              << " for message: " << messageId;
    return;
  }
  
  // 检查是否已收到该分片
  if (!msg.fragments[fragment.header.fragmentIndex].empty())
  {
    LOG_WARN << "Duplicate fragment: " << fragment.header.fragmentIndex 
              << " for message: " << messageId;
    return;
  }
  
  // 保存分片
  msg.fragments[fragment.header.fragmentIndex] = fragment.data;
  msg.receivedFragments++;
  
  // 检查是否所有分片都已收到
  if (msg.receivedFragments == msg.totalFragments)
  {
    // 重组消息
    CompleteMessage completeMsg;
    completeMsg.messageId = messageId;
    completeMsg.userId = msg.userId;
    completeMsg.groupId = msg.groupId;
    completeMsg.timestamp = Timestamp::now();
    
    for (const auto& frag : msg.fragments)
    {
      completeMsg.data.append(frag);
    }
    
    // 移除挂起的消息
    pendingMessages_.erase(it);
    
    // 回调处理完整消息
    loop_->queueInLoop(std::bind(messageCompleteCallback_, completeMsg));
  }
}

void MessageReassembler::cleanupExpiredMessages()
{
  MutexLockGuard lock(mutex_);
  
  Timestamp now = Timestamp::now();
  Timestamp timeout = now.addSeconds(-kMessageTimeoutSeconds);
  
  for (auto it = pendingMessages_.begin(); it != pendingMessages_.end();)
  {
    if (it->second.createTime < timeout)
    {
      LOG_WARN << "Cleaning up expired message: " << it->first;
      it = pendingMessages_.erase(it);
    }
    else
    {
      ++it;
    }
  }
}

// 实现MessageRouter
void MessageRouter::addConnection(uint64_t userId, const TcpConnectionPtr& conn)
{
  MutexLockGuard lock(mutex_);
  
  ConnectionContext ctx;
  ctx.connection = conn;
  ctx.userId = userId;
  ctx.lastActiveTime = Timestamp::now();
  
  userConnections_[userId] = ctx;
  LOG_INFO << "User " << userId << " connected, total connections: " << userConnections_.size();
}

void MessageRouter::removeConnection(uint64_t userId)
{
  MutexLockGuard lock(mutex_);
  
  auto it = userConnections_.find(userId);
  if (it != userConnections_.end())
  {
    // 从所有组中移除用户
    for (auto& groupEntry : groupUsers_)
    {
      groupEntry.second.erase(userId);
    }
    
    userConnections_.erase(it);
    LOG_INFO << "User " << userId << " disconnected, total connections: " << userConnections_.size();
  }
}

void MessageRouter::addUserToGroup(uint64_t userId, uint32_t groupId)
{
  MutexLockGuard lock(mutex_);
  
  auto it = userConnections_.find(userId);
  if (it != userConnections_.end())
  {
    it->second.groups.insert(groupId);
    groupUsers_[groupId].insert(userId);
    LOG_INFO << "User " << userId << " added to group " << groupId;
  }
}

void MessageRouter::removeUserFromGroup(uint64_t userId, uint32_t groupId)
{
  MutexLockGuard lock(mutex_);
  
  auto it = userConnections_.find(userId);
  if (it != userConnections_.end())
  {
    it->second.groups.erase(groupId);
    auto groupIt = groupUsers_.find(groupId);
    if (groupIt != groupUsers_.end())
    {
      groupIt->second.erase(userId);
      if (groupIt->second.empty())
      {
        groupUsers_.erase(groupIt);
      }
    }
    LOG_INFO << "User " << userId << " removed from group " << groupId;
  }
}

void MessageRouter::routeMessage(const CompleteMessage& message)
{
  MutexLockGuard lock(mutex_);
  
  if (message.groupId == 0)
  {
    // 单播消息
    auto it = userConnections_.find(message.userId);
    if (it != userConnections_.end())
    {
      if (it->second.connection->connected())
      {
        // 分片发送消息
        sendMessageToConnection(it->second.connection, message);
      }
      else
      {
        LOG_WARN << "User " << message.userId << " connection not active";
      }
    }
    else
    {
      LOG_WARN << "User " << message.userId << " not found";
    }
  }
  else
  {
    // 组播消息
    auto groupIt = groupUsers_.find(message.groupId);
    if (groupIt != groupUsers_.end())
    {
      for (uint64_t userId : groupIt->second)
      {
        auto userIt = userConnections_.find(userId);
        if (userIt != userConnections_.end() && userIt->second.connection->connected())
        {
          // 分片发送消息
          sendMessageToConnection(userIt->second.connection, message);
        }
      }
    }
    else
    {
      LOG_WARN << "Group " << message.groupId << " not found";
    }
  }
}

void MessageRouter::sendMessageToConnection(const TcpConnectionPtr& conn, const CompleteMessage& message)
{
  const std::string& data = message.data;
  size_t totalSize = data.size();
  
  if (totalSize == 0)
  {
    LOG_WARN << "Empty message, skipping";
    return;
  }
  
  // 计算分片数量
    size_t fragmentCount = (totalSize + kMaxFragmentSize - 1) / kMaxFragmentSize;
  
  // 创建并发送每个分片
  for (size_t i = 0; i < fragmentCount; ++i)
  {
    MessageFragment fragment;
    fragment.header.messageId = message.messageId;
    fragment.header.totalLength = static_cast<uint32_t>(totalSize);
    fragment.header.fragmentCount = static_cast<uint32_t>(fragmentCount);
    fragment.header.fragmentIndex = static_cast<uint32_t>(i);
    fragment.header.userId = message.userId;
    fragment.header.groupId = message.groupId;
    fragment.header.flags = 0;
    
    // 计算分片数据的起始和结束位置
    size_t start = i * kMaxFragmentSize;
    size_t end = std::min(start + kMaxFragmentSize, totalSize);
    fragment.data = data.substr(start, end - start);
    
    // 序列化分片并发送
    Buffer buf;
    serializeMessageFragment(fragment, &buf);
    
    // 使用queueInLoop确保在IO线程中发送
    loop_->queueInLoop([conn, buf]() {
      if (conn->connected()) {
        conn->send(buf);
      }
    });
    
    LOG_DEBUG << "Sent fragment " << i + 1 << "/" << fragmentCount 
              << " for message " << message.messageId 
              << " size: " << fragment.data.size();
  }
}

void MessageRouter::serializeMessageFragment(const MessageFragment& fragment, Buffer* buf)
{
  // 主机字节序转换为网络字节序
  uint32_t messageId = sockets::hostToNetwork32(fragment.header.messageId);
  uint32_t totalLength = sockets::hostToNetwork32(fragment.header.totalLength);
  uint32_t fragmentCount = sockets::hostToNetwork32(fragment.header.fragmentCount);
  uint32_t fragmentIndex = sockets::hostToNetwork32(fragment.header.fragmentIndex);
  uint64_t userId = sockets::hostToNetwork64(fragment.header.userId);
  uint32_t groupId = sockets::hostToNetwork32(fragment.header.groupId);
  uint32_t flags = sockets::hostToNetwork32(fragment.header.flags);
  
  // 写入头部
  buf->append(reinterpret_cast<const char*>(&messageId), 4);
  buf->append(reinterpret_cast<const char*>(&totalLength), 4);
  buf->append(reinterpret_cast<const char*>(&fragmentCount), 4);
  buf->append(reinterpret_cast<const char*>(&fragmentIndex), 4);
  buf->append(reinterpret_cast<const char*>(&userId), 8);
  buf->append(reinterpret_cast<const char*>(&groupId), 4);
  buf->append(reinterpret_cast<const char*>(&flags), 4);
  
  // 写入数据
  buf->append(fragment.data);
}

// 实现ClusterManager
void ClusterManager::addNode(const InetAddress& address)
{
  MutexLockGuard lock(mutex_);
  
  std::string key = address.toIpPort();
  auto it = nodes_.find(key);
  
  if (it == nodes_.end())
  {
    ClusterNode node;
    node.address = address;
    node.client.reset(new TcpClient(loop_, address, "ClusterNode"));
    node.load = 0;
    node.isActive = false;
    
    node.client->setConnectionCallback(
      std::bind(&ClusterManager::onClusterConnection, this, std::placeholders::_1));
    node.client->setMessageCallback(
      std::bind(&ClusterManager::onClusterMessage, this, std::placeholders::_1, 
                std::placeholders::_2, std::placeholders::_3));
    
    node.client->connect();
    nodes_[key] = node;
    LOG_INFO << "Added cluster node: " << key;
  }
}

void ClusterManager::removeNode(const InetAddress& address)
{
  MutexLockGuard lock(mutex_);
  
  std::string key = address.toIpPort();
  auto it = nodes_.find(key);
  
  if (it != nodes_.end())
  {
    it->second.client->disconnect();
    nodes_.erase(it);
    LOG_INFO << "Removed cluster node: " << key;
  }
}

void ClusterManager::routeToCluster(const CompleteMessage& message)
{
  MutexLockGuard lock(mutex_);
  
  if (nodes_.empty())
  {
    LOG_WARN << "No cluster nodes available";
    return;
  }
  
  // 选择负载最低的节点
  ClusterNode* selectedNode = nullptr;
  int minLoad = INT_MAX;
  
  for (auto& entry : nodes_)
  {
    if (entry.second.isActive && entry.second.load.get() < minLoad)
    {
      selectedNode = &entry.second;
      minLoad = entry.second.load.get();
    }
  }
  
  if (selectedNode)
  {
    // 分片发送消息到集群节点
    const std::string& data = message.data;
    size_t totalSize = data.size();
    
    if (totalSize == 0)
    {
      LOG_WARN << "Empty message, skipping";
      return;
    }
    
    // 计算分片数量
    size_t fragmentCount = (totalSize + kMaxFragmentSize - 1) / kMaxFragmentSize;
    
    // 创建并发送每个分片
    for (size_t i = 0; i < fragmentCount; ++i)
    {
      MessageFragment fragment;
      fragment.header.messageId = message.messageId;
      fragment.header.totalLength = static_cast<uint32_t>(totalSize);
      fragment.header.fragmentCount = static_cast<uint32_t>(fragmentCount);
      fragment.header.fragmentIndex = static_cast<uint32_t>(i);
      fragment.header.userId = message.userId;
      fragment.header.groupId = message.groupId;
      fragment.header.flags = 0;
      
      // 计算分片数据的起始和结束位置
      size_t start = i * kMaxFragmentSize;
      size_t end = std::min(start + kMaxFragmentSize, totalSize);
      fragment.data = data.substr(start, end - start);
      
      // 序列化分片并发送
      Buffer buf;
      MessageGateway::serializeMessageFragment(fragment, &buf);
      
      // 使用queueInLoop确保在IO线程中发送
      loop_->queueInLoop([conn = selectedNode->client->connection(), buf]() {
        if (conn && conn->connected()) {
          conn->send(buf);
        }
      });
      
      LOG_DEBUG << "Sent cluster fragment " << i + 1 << "/" << fragmentCount 
                << " for message " << message.messageId 
                << " size: " << fragment.data.size();
    }
    
    selectedNode->load.increment();
    LOG_INFO << "Routing message to cluster node: " << selectedNode->address.toIpPort();
  }
  else
  {
    LOG_WARN << "No active cluster nodes available";
  }
}

void ClusterManager::onClusterConnection(const TcpConnectionPtr& conn)
{
  MutexLockGuard lock(mutex_);
  
  if (conn->connected())
  {
    std::string key = conn->peerAddress().toIpPort();
    auto it = nodes_.find(key);
    if (it != nodes_.end())
    {
      it->second.isActive = true;
      LOG_INFO << "Cluster node connected: " << key;
    }
  }
  else
  {
    std::string key = conn->peerAddress().toIpPort();
    auto it = nodes_.find(key);
    if (it != nodes_.end())
    {
      it->second.isActive = false;
      LOG_INFO << "Cluster node disconnected: " << key;
    }
  }
}

void ClusterManager::onClusterMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp receiveTime)
{
  // 处理来自集群节点的消息
  MessageFragment fragment;
  while (MessageGateway::parseMessageFragment(buf, &fragment))
  {
    // 重组消息
    reassembler_->onFragment(fragment);
    LOG_INFO << "Received cluster message fragment: " << fragment.header.messageId;
  }
}

// 实现MessageGateway
MessageGateway::MessageGateway(EventLoop* loop, const InetAddress& listenAddr)
  : loop_(loop),
    clientServer_(loop, listenAddr, "MessageGateway", TcpServer::kReusePort),
    reassembler_(new MessageReassembler(loop, std::bind(&MessageGateway::onMessageComplete, this, std::placeholders::_1))),
    router_(new MessageRouter(loop, std::bind(&MessageGateway::onMessageRoute, this, std::placeholders::_1))),
    clusterManager_(new ClusterManager(loop, std::bind(&MessageGateway::onClusterMessage, this, std::placeholders::_1))),
    totalConnections_(0),
    activeConnections_(0)
{
  clientServer_.setConnectionCallback(std::bind(&MessageGateway::onClientConnection, this, std::placeholders::_1));
  clientServer_.setMessageCallback(std::bind(&MessageGateway::onClientMessage, this, std::placeholders::_1, 
                                              std::placeholders::_2, std::placeholders::_3));
  
  // 设置线程池大小，根据CPU核心数调整
  clientServer_.setThreadNum(std::thread::hardware_concurrency());
  
  // 启用TCP_NODELAY和SO_KEEPALIVE优化
  clientServer_.setConnectionCallback([this](const TcpConnectionPtr& conn) {
    if (conn->connected()) {
      conn->setTcpNoDelay(true);
      conn->setKeepAlive(true);
      onClientConnection(conn);
    } else {
      onClientConnection(conn);
    }
  });
  
  // 定期清理超时消息和空闲连接
  loop_->runEvery(10.0, std::bind(&MessageReassembler::cleanupExpiredMessages, reassembler_.get()));
  loop_->runEvery(60.0, std::bind(&MessageGateway::cleanupIdleConnections, this));
  
  // 定期输出连接统计
  loop_->runEvery(5.0, std::bind(&MessageGateway::printConnectionStats, this));
}

MessageGateway::~MessageGateway()
{
}

void MessageGateway::start()
{
  clientServer_.start();
  LOG_INFO << "MessageGateway started on " << clientServer_.ipPort();
}

void MessageGateway::addClusterNode(const InetAddress& address)
{
  clusterManager_->addNode(address);
}

void MessageGateway::onClientConnection(const TcpConnectionPtr& conn)
{
  if (conn->connected())
  {
    LOG_INFO << "Client connected: " << conn->peerAddress().toIpPort();
    totalConnections_.increment();
    activeConnections_.increment();
    
    // 设置连接上下文，存储用户ID和最后活跃时间
    uint64_t userId = generateUserId(); // 生成唯一用户ID
    conn->setContext(userId);
    
    ConnectionContext ctx;
    ctx.connection = conn;
    ctx.userId = userId;
    ctx.lastActiveTime = Timestamp::now();
    
    { // 加锁保护连接映射
      MutexLockGuard lock(connectionMutex_);
      connectionMap_[conn->name()] = ctx;
    }
    
    router_->addConnection(userId, conn);
    
    // 用户加入默认组
    uint32_t defaultGroupId = 1;
    router_->addUserToGroup(userId, defaultGroupId);
    
    LOG_INFO << "Total connections: " << totalConnections_.get() 
             << ", Active connections: " << activeConnections_.get();
  }
  else
  {
    LOG_INFO << "Client disconnected: " << conn->peerAddress().toIpPort();
    activeConnections_.decrement();
    
    // 从连接映射中移除
    { // 加锁保护连接映射
      MutexLockGuard lock(connectionMutex_);
      connectionMap_.erase(conn->name());
    }
    
    // 从上下文中获取用户ID
    uint64_t userId = 0;
    if (conn->hasContext()) {
      userId = boost::any_cast<uint64_t>(conn->getContext());
    }
    
    // 用户离开默认组
    uint32_t defaultGroupId = 1;
    router_->removeUserFromGroup(userId, defaultGroupId);
    
    router_->addConnection(userId, conn);
    
    // 用户加入默认组
    uint32_t defaultGroupId = 1;
    router_->addUserToGroup(userId, defaultGroupId);
    
    LOG_INFO << "Total connections: " << totalConnections_.get() 
             << ", Active connections: " << activeConnections_.get();
  }
}

void MessageGateway::onClientMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp receiveTime)
{
  // 更新连接的最后活跃时间
  if (conn->hasContext()) {
    uint64_t userId = boost::any_cast<uint64_t>(conn->getContext());
    
    { // 加锁保护连接映射
      MutexLockGuard lock(connectionMutex_);
      auto it = connectionMap_.find(conn->name());
      if (it != connectionMap_.end()) {
        it->second.lastActiveTime = receiveTime;
      }
    }
  }
  
  // 解析消息分片
  MessageFragment fragment;
  while (parseMessageFragment(buf, &fragment))
  {
    // 重组消息
    reassembler_->onFragment(fragment);
  }
}

void MessageGateway::onMessageComplete(const CompleteMessage& message)
{
  LOG_INFO << "Message complete: " << message.messageId 
           << " from user: " << message.userId 
           << " to group: " << message.groupId 
           << " size: " << message.data.size();
  
  // 路由消息到本地客户端或集群节点
  if (message.groupId == 0)
  {
    // 单播消息，路由到本地客户端
    router_->routeMessage(message);
  }
  else
  {
    // 组播消息，路由到集群节点
    clusterManager_->routeToCluster(message);
  }
}

void MessageGateway::onMessageRoute(const CompleteMessage& message)
{
  LOG_INFO << "Routing message: " << message.messageId;
  
  // 查找用户连接
  MutexLockGuard lock(connectionMutex_);
  for (const auto& entry : connectionMap_)
  {
    if (entry.second.userId == message.userId)
    {
      // 分片发送消息到客户端
      router_->sendMessageToConnection(entry.second.connection, message);
      break;
    }
  }
}

void MessageGateway::onClusterMessage(const CompleteMessage& message)
{
  // 处理来自集群节点的消息
  LOG_INFO << "Received cluster message: " << message.messageId;
  
  // 路由消息到本地客户端
  router_->routeMessage(message);
}

uint64_t MessageGateway::generateUserId()
{
  // 生成唯一用户ID，可以使用原子递增或其他方式
  static AtomicInt64 userIdGenerator(0);
  return userIdGenerator.increment();
}

void MessageGateway::cleanupIdleConnections()
{
  LOG_INFO << "Cleaning up idle connections...";
  
  Timestamp now = Timestamp::now();
  Timestamp idleTimeout = now.addSeconds(300); // 5分钟空闲超时
  
  std::vector<TcpConnectionPtr> idleConnections;
  
  { // 加锁保护连接映射
    MutexLockGuard lock(connectionMutex_);
    
    for (auto it = connectionMap_.begin(); it != connectionMap_.end();)
    {
      if (it->second.lastActiveTime < idleTimeout)
      {
        idleConnections.push_back(it->second.connection);
        it = connectionMap_.erase(it);
      }
      else
      {
        ++it;
      }
    }
  }
  
  // 断开空闲连接
  for (const auto& conn : idleConnections)
  {
    if (conn->connected())
    {
      LOG_INFO << "Disconnecting idle connection: " << conn->peerAddress().toIpPort();
      conn->shutdown();
      activeConnections_.decrement();
    }
  }
  
  LOG_INFO << "Cleaned up " << idleConnections.size() << " idle connections";
}

void MessageGateway::printConnectionStats()
{
  LOG_INFO << "Connection stats - Total: " << totalConnections_.get() 
           << ", Active: " << activeConnections_.get() 
           << ", Pending messages: " << reassembler_->getPendingMessageCount();
}

bool MessageGateway::parseMessageFragment(Buffer* buf, MessageFragment* fragment)
{
  if (buf->readableBytes() < kMessageHeaderSize)
  {
    return false;
  }
  
  // 读取头部
  MessageHeader header;
  
  // 使用Buffer类的readInt32和readInt64方法读取头部信息
  header.messageId = buf->readInt32();
  header.totalLength = buf->readInt32();
  header.fragmentCount = buf->readInt32();
  header.fragmentIndex = buf->readInt32();
  header.userId = buf->readInt64();
  header.groupId = buf->readInt32();
  header.flags = buf->readInt32();
  
  // 计算分片数据大小
  size_t fragmentSize = kMaxFragmentSize;
  if (header.fragmentIndex == header.fragmentCount - 1)
  {
    fragmentSize = header.totalLength - (header.fragmentIndex * kMaxFragmentSize);
  }
  
  if (buf->readableBytes() < fragmentSize)
  {
    return false;
  }
  
  // 读取数据
  fragment->header = header;
  fragment->data = buf->retrieveAsString(fragmentSize);
  
  return true;
}

void MessageGateway::serializeMessageFragment(const MessageFragment& fragment, Buffer* buf)
{
  // 主机字节序转换为网络字节序
  uint32_t messageId = sockets::hostToNetwork32(fragment.header.messageId);
  uint32_t totalLength = sockets::hostToNetwork32(fragment.header.totalLength);
  uint32_t fragmentCount = sockets::hostToNetwork32(fragment.header.fragmentCount);
  uint32_t fragmentIndex = sockets::hostToNetwork32(fragment.header.fragmentIndex);
  uint64_t userId = sockets::hostToNetwork64(fragment.header.userId);
  uint32_t groupId = sockets::hostToNetwork32(fragment.header.groupId);
  uint32_t flags = sockets::hostToNetwork32(fragment.header.flags);
  
  // 写入头部
  buf->appendInt32(messageId);
  buf->appendInt32(totalLength);
  buf->appendInt32(fragmentCount);
  buf->appendInt32(fragmentIndex);
  buf->appendInt64(userId);
  buf->appendInt32(groupId);
  buf->appendInt32(flags);
  
  // 写入数据
  buf->append(fragment.data);
}