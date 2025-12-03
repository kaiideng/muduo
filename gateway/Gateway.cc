// Copyright 2023, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include "Gateway.h"
#include <muduo/base/Logging.h>
#include <muduo/base/Timestamp.h>
#include <muduo/net/InetAddress.h>
#include <muduo/net/TcpConnection.h>
#include <muduo/net/Buffer.h>
#include <random>
#include <sstream>
#include "Monitor.h"

namespace gateway
{

Gateway::Gateway(muduo::net::EventLoop* loop, const muduo::net::InetAddress& listenAddr, const std::string& nameArg)
    : loop_(loop),
      server_(loop, listenAddr, nameArg),
      started_(0),
      clusterManager_(loop, std::bind(&Gateway::handleClusterRouteMessage, this, std::placeholders::_1, std::placeholders::_2)),
      fragmenter_(),
      monitor_(loop, 1)
{
    server_.setConnectionCallback(std::bind(&Gateway::onConnection, this, std::placeholders::_1));
    server_.setMessageCallback(std::bind(&Gateway::onMessage, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
    server_.setWriteCompleteCallback(std::bind(&Gateway::onWriteComplete, this, std::placeholders::_1));

    // 设置监控回调
    monitor_.setMonitorCallback([this](const MonitorData& data) {
        LOG_INFO << "Monitor data: " << data.toJson().dump();
    });
}

Gateway::~Gateway()
{
}

void Gateway::start()
{
    if (started_.incrementAndGet() == 1)
    {
        server_.start();
        monitor_.start();
        LOG_INFO << "Gateway started on " << server_.ipPort();
    }
}

void Gateway::setThreadNum(int numThreads)
{
    server_.setThreadNum(numThreads);
}

void Gateway::addUserToGroup(int64_t userId, int64_t groupId)
{
    userGroup_.addUserToGroup(userId, groupId);
    monitor_.updateUserGroupStats(userGroup_.getUserCount(), userGroup_.getGroupCount());
}

void Gateway::removeUserFromGroup(int64_t userId, int64_t groupId)
{
    userGroup_.removeUserFromGroup(userId, groupId);
    monitor_.updateUserGroupStats(userGroup_.getUserCount(), userGroup_.getGroupCount());
}

void Gateway::removeUserFromAllGroups(int64_t userId)
{
    userGroup_.removeUserFromAllGroups(userId);
    monitor_.updateUserGroupStats(userGroup_.getUserCount(), userGroup_.getGroupCount());
}

void Gateway::addClusterNode(const std::string& nodeId, const muduo::net::InetAddress& address)
{
    clusterManager_.addNode(nodeId, address);
}

void Gateway::removeClusterNode(const std::string& nodeId)
{
    clusterManager_.removeNode(nodeId);
}

void Gateway::onConnection(const TcpConnectionPtr& conn)
{
    LOG_INFO << "Connection " << conn->name() << " " << (conn->connected() ? "up" : "down");

    if (conn->connected())
    {
        monitor_.onConnectionEstablished();

        MutexLockGuard lock(connectionMutex_);
        connections_[conn->name()] = conn;
    }
    else
    {
        monitor_.onConnectionClosed();

        MutexLockGuard lock(connectionMutex_);
        auto userIdIt = connNameToUserId_.find(conn->name());
        if (userIdIt != connNameToUserId_.end())
        {
            int64_t userId = userIdIt->second;
            userIdToConnName_.erase(userId);
            connNameToUserId_.erase(userIdIt);
            removeUserFromAllGroups(userId);
        }
        connections_.erase(conn->name());
    }
}

void Gateway::onMessage(const TcpConnectionPtr& conn, muduo::net::Buffer* buf, muduo::Timestamp time)
{
    while (buf->readableBytes() >= sizeof(MessageHeader))
    {
        Message message = Message::deserialize(buf);
        if (!message.isValid())
        {
            LOG_WARN << "Invalid message received from " << conn->name();
            conn->shutdown();
            break;
        }

        monitor_.onMessageReceived(message.payload().size() + sizeof(MessageHeader));

        switch (message.header().type)
        {
            case MessageType::kRegisterUser:
                handleRegisterUser(conn, message);
                break;
            case MessageType::kUnregisterUser:
                handleUnregisterUser(conn, message);
                break;
            case MessageType::kUserMessage:
                handleUserMessage(conn, message);
                break;
            case MessageType::kGroupMessage:
                handleGroupMessage(conn, message);
                break;
            case MessageType::kFragment:
                handleFragment(conn, message);
                break;
            case MessageType::kFragmentAck:
                handleFragmentAck(conn, message);
                break;
            case MessageType::kHeartbeat:
                handleHeartbeat(conn, message);
                break;
            default:
                LOG_WARN << "Unknown message type: " << static_cast<int>(message.header().type);
                break;
        }
    }
}

void Gateway::onWriteComplete(const TcpConnectionPtr& conn)
{
    LOG_DEBUG << "Write complete for connection " << conn->name();
}

void Gateway::handleRegisterUser(const TcpConnectionPtr& conn, const Message& msg)
{
    // 解析用户ID
    int64_t userId = 0;
    std::istringstream iss(msg.payload());
    iss >> userId;

    if (userId <= 0)
    {
        LOG_WARN << "Invalid user ID: " << userId;
        return;
    }

    MutexLockGuard lock(connectionMutex_);

    // 检查用户是否已注册
    auto existingConnIt = userIdToConnName_.find(userId);
    if (existingConnIt != userIdToConnName_.end())
    {
        LOG_WARN << "User " << userId << " already registered with connection " << existingConnIt->second;
        // 关闭旧连接
        auto connIt = connections_.find(existingConnIt->second);
        if (connIt != connections_.end())
        {
            connIt->second->shutdown();
        }
        // 移除旧映射
        connNameToUserId_.erase(existingConnIt->second);
        userIdToConnName_.erase(existingConnIt);
    }

    // 建立新映射
    userIdToConnName_[userId] = conn->name();
    connNameToUserId_[conn->name()] = userId;

    LOG_INFO << "User " << userId << " registered with connection " << conn->name();

    // 更新监控数据
    monitor_.updateUserGroupStats(userGroup_.getUserCount(), userGroup_.getGroupCount());

    // 发送确认消息
    Message ackMsg(MessageType::kAck);
    ackMsg.header().messageId = msg.header().messageId;
    ackMsg.setPayload("OK");
    conn->send(&ackMsg);
}

void Gateway::handleUnregisterUser(const TcpConnectionPtr& conn, const Message& msg)
{
    MutexLockGuard lock(connectionMutex_);

    auto userIdIt = connNameToUserId_.find(conn->name());
    if (userIdIt == connNameToUserId_.end())
    {
        LOG_WARN << "Connection " << conn->name() << " not registered as a user";
        return;
    }

    int64_t userId = userIdIt->second;
    userIdToConnName_.erase(userId);
    connNameToUserId_.erase(userIdIt);
    removeUserFromAllGroups(userId);

    LOG_INFO << "User " << userId << " unregistered from connection " << conn->name();

    // 更新监控数据
    monitor_.updateUserGroupStats(userGroup_.getUserCount(), userGroup_.getGroupCount());

    // 发送确认消息
    Message ackMsg(MessageType::kAck);
    ackMsg.header().messageId = msg.header().messageId;
    ackMsg.setPayload("OK");
    conn->send(&ackMsg);
}

void Gateway::handleUserMessage(const TcpConnectionPtr& conn, const Message& msg)
{
    // 解析目标用户ID和消息内容
    std::istringstream iss(msg.payload());
    int64_t targetUserId = 0;
    std::string content;

    iss >> targetUserId;
    std::getline(iss, content);
    if (!content.empty() && content[0] == ' ')
    {
        content.erase(0, 1);
    }

    if (targetUserId <= 0)
    {
        LOG_WARN << "Invalid target user ID: " << targetUserId;
        return;
    }

    // 检查目标用户是否在线
    TcpConnectionPtr targetConn;
    {
        MutexLockGuard lock(connectionMutex_);
        auto connIt = userIdToConnName_.find(targetUserId);
        if (connIt != userIdToConnName_.end())
        {
            auto it = connections_.find(connIt->second);
            if (it != connections_.end())
            {
                targetConn = it->second;
            }
        }
    }

    if (targetConn)
    {
        // 本地发送消息
        sendMessageToUser(targetUserId, msg);
    }
    else
    {
        // 跨集群路由消息
        std::string bestNode = clusterManager_.selectBestNode();
        if (!bestNode.empty())
        {
            sendMessageToClusterNode(bestNode, msg);
        }
        else
        {
            LOG_WARN << "No available cluster nodes to route message to user " << targetUserId;
        }
    }
}

void Gateway::handleGroupMessage(const TcpConnectionPtr& conn, const Message& msg)
{
    // 解析目标群组ID和消息内容
    std::istringstream iss(msg.payload());
    int64_t targetGroupId = 0;
    std::string content;

    iss >> targetGroupId;
    std::getline(iss, content);
    if (!content.empty() && content[0] == ' ')
    {
        content.erase(0, 1);
    }

    if (targetGroupId <= 0)
    {
        LOG_WARN << "Invalid target group ID: " << targetGroupId;
        return;
    }

    // 获取组成员
    UserGroup::UserIdSet members = userGroup_.getGroupMembers(targetGroupId);

    // 本地发送消息给组成员
    for (int64_t userId : members)
    {
        sendMessageToUser(userId, msg);
    }

    // 跨集群路由消息
    std::vector<std::string> nodes = clusterManager_.getAllNodes();
    for (const std::string& nodeId : nodes)
    {
        if (clusterManager_.isNodeConnected(nodeId))
        {
            sendMessageToClusterNode(nodeId, msg);
        }
    }
}

void Gateway::handleFragment(const TcpConnectionPtr& conn, const Message& msg)
{
    // 反序列化分片
    MessageFragment fragment = deserializeFragment(msg.payload());

    if (fragment.messageId == 0 || fragment.fragmentIndex < 0 || fragment.totalFragments <= 0)
    {
        LOG_WARN << "Invalid fragment received from " << conn->name();
        return;
    }

    // 获取或创建重组器
    std::shared_ptr<MessageReassembler> reassembler;
    {
        MutexLockGuard lock(reassemblerMutex_);
        auto it = reassemblers_.find(fragment.messageId);
        if (it == reassemblers_.end())
        {
            reassembler = std::make_shared<MessageReassembler>(fragment.messageId, fragment.totalFragments,
                [this](const Message& reassembledMsg) {
                    // 处理重组后的消息
                    handleReassembledMessage(reassembledMsg);
                });
            reassemblers_[fragment.messageId] = reassembler;
        }
        else
        {
            reassembler = it->second;
        }
    }

    // 添加分片
    if (reassembler->addFragment(fragment, muduo::Timestamp::now()))
    {
        // 发送分片确认
        sendFragmentAck(conn, fragment.messageId, fragment.fragmentIndex);

        // 如果重组完成，移除重组器
        if (reassembler->isComplete())
        {
            MutexLockGuard lock(reassemblerMutex_);
            reassemblers_.erase(fragment.messageId);
            monitor_.onMessageReassembled();
        }
    }
}

void Gateway::handleFragmentAck(const TcpConnectionPtr& conn, const Message& msg)
{
    // 解析确认信息
    int64_t messageId = 0;
    int fragmentIndex = 0;
    std::istringstream iss(msg.payload());
    iss >> messageId >> fragmentIndex;

    if (messageId == 0 || fragmentIndex < 0)
    {
        LOG_WARN << "Invalid fragment ack received from " << conn->name();
        return;
    }

    // 移除分片重传定时器
    MutexLockGuard lock(connectionMutex_);
    int64_t timerKey = (messageId << 32) | fragmentIndex;
    auto timerIt = fragmentTimers_.find(timerKey);
    if (timerIt != fragmentTimers_.end())
    {
        loop_->cancel(timerIt->second);
        fragmentTimers_.erase(timerIt);
    }

    monitor_.onFragmentAcked();
}

void Gateway::handleClusterRouteMessage(const std::string& nodeId, const std::string& data)
{
    // 反序列化消息
    muduo::net::Buffer buf;
    buf.append(data.data(), data.size());
    Message message = Message::deserialize(&buf);

    if (!message.isValid())
    {
        LOG_WARN << "Invalid cluster route message from node " << nodeId;
        return;
    }

    // 处理路由过来的消息
    switch (message.header().type)
    {
        case MessageType::kUserMessage:
            handleUserMessage(nullptr, message);
            break;
        case MessageType::kGroupMessage:
            handleGroupMessage(nullptr, message);
            break;
        default:
            LOG_WARN << "Unknown cluster route message type: " << static_cast<int>(message.header().type);
            break;
    }
}

void Gateway::handleHeartbeat(const TcpConnectionPtr& conn, const Message& msg)
{
    // 发送心跳响应
    Message ackMsg(MessageType::kHeartbeat);
    ackMsg.header().messageId = msg.header().messageId;
    ackMsg.setPayload("PONG");
    conn->send(&ackMsg);
}

void Gateway::handleReassembledMessage(const Message& message)
{
    // 根据消息类型处理重组后的消息
    switch (message.header().type)
    {
        case MessageType::kUserMessage:
            handleUserMessage(nullptr, message);
            break;
        case MessageType::kGroupMessage:
            handleGroupMessage(nullptr, message);
            break;
        default:
            LOG_WARN << "Unknown reassembled message type: " << static_cast<int>(message.header().type);
            break;
    }
}

void Gateway::sendMessageToUser(int64_t userId, const Message& msg)
{
    TcpConnectionPtr conn;
    {
        MutexLockGuard lock(connectionMutex_);
        auto connIt = userIdToConnName_.find(userId);
        if (connIt != userIdToConnName_.end())
        {
            auto it = connections_.find(connIt->second);
            if (it != connections_.end())
            {
                conn = it->second;
            }
        }
    }

    if (!conn)
    {
        LOG_WARN << "User " << userId << " not found or not connected";
        return;
    }

    // 检查消息大小，如果超过最大大小则分片发送
    size_t messageSize = msg.payload().size() + sizeof(MessageHeader);
    if (messageSize > kMaxMessageSize)
    {
        monitor_.onMessageFragmented();
        std::vector<Message> fragmentMessages = fragmenter_.fragmentMessageToMessages(msg);
        for (const Message& fragmentMsg : fragmentMessages)
        {
            sendFragment(conn, deserializeFragment(fragmentMsg.payload()));
        }
    }
    else
    {
        // 直接发送消息
        conn->send(&msg);
    }
}

void Gateway::sendMessageToGroup(int64_t groupId, const Message& msg)
{
    UserGroup::UserIdSet members = userGroup_.getGroupMembers(groupId);
    for (int64_t userId : members)
    {
        sendMessageToUser(userId, msg);
    }
}

void Gateway::sendMessageToClusterNode(const std::string& nodeId, const Message& msg)
{
    if (!clusterManager_.isNodeConnected(nodeId))
    {
        LOG_WARN << "Cluster node " << nodeId << " not connected";
        return;
    }

    // 序列化消息
    muduo::net::Buffer buf;
    msg.serialize(&buf);

    // 发送到集群节点
    clusterManager_.sendMessageToNode(nodeId, buf.retrieveAllAsString());
}

void Gateway::sendFragment(const TcpConnectionPtr& conn, const MessageFragment& fragment)
{
    // 创建分片消息
    Message fragmentMsg(MessageType::kFragment);
    fragmentMsg.header().messageId = fragment.messageId;
    fragmentMsg.header().timestamp = muduo::Timestamp::now().microSecondsSinceEpoch() / 1000000;

    // 序列化分片到负载
    std::string fragmentData;
    serializeFragment(fragment, &fragmentData);
    fragmentMsg.setPayload(std::move(fragmentData));

    // 发送分片
    conn->send(&fragmentMsg);
    monitor_.onFragmentSent();

    // 设置分片重传定时器
    MutexLockGuard lock(connectionMutex_);
    int64_t timerKey = (fragment.messageId << 32) | fragment.fragmentIndex;
    auto timerIt = fragmentTimers_.find(timerKey);
    if (timerIt != fragmentTimers_.end())
    {
        loop_->cancel(timerIt->second);
        fragmentTimers_.erase(timerIt);
    }

    muduo::net::TimerId timerId = loop_->runAfter(kFragmentTimeout / 1000.0,
        std::bind(&Gateway::onFragmentTimeout, this, fragment.messageId, fragment.fragmentIndex, conn));
    fragmentTimers_[timerKey] = timerId;
}

void Gateway::sendFragmentAck(const TcpConnectionPtr& conn, int64_t messageId, int fragmentIndex)
{
    Message ackMsg(MessageType::kFragmentAck);
    ackMsg.header().messageId = messageId;
    ackMsg.setPayload(std::to_string(messageId) + " " + std::to_string(fragmentIndex));
    conn->send(&ackMsg);
}

void Gateway::onFragmentTimeout(int64_t messageId, int fragmentIndex, const TcpConnectionPtr& conn)
{
    MutexLockGuard lock(connectionMutex_);
    int64_t timerKey = (messageId << 32) | fragmentIndex;
    fragmentTimers_.erase(timerKey);

    monitor_.onFragmentTimeout();
    LOG_WARN << "Fragment timeout: messageId=" << messageId << ", fragmentIndex=" << fragmentIndex;

    // 这里可以实现分片重传逻辑
    // 简单起见，这里只记录日志，不进行重传
}

} // namespace gateway
