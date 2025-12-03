// Copyright 2023, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include <muduo/base/Logging.h>
#include <muduo/net/EventLoop.h>
#include <muduo/net/TcpServer.h>
#include <muduo/net/InetAddress.h>
#include <muduo/net/Buffer.h>
#include <iostream>
#include <unordered_map>
#include "Message.h"

using namespace muduo;
using namespace muduo::net;
using namespace gateway;

class TestServer
{
private:
    EventLoop* loop_;
    TcpServer server_;
    std::unordered_map<uint32_t, TcpConnectionPtr> userConnections_;
    MutexLock mutex_;

public:
    TestServer(EventLoop* loop, const InetAddress& listenAddr)
        : loop_(loop),
          server_(loop, listenAddr, "TestServer")
    {
        server_.setConnectionCallback(
            std::bind(&TestServer::onConnection, this, std::placeholders::_1));
        server_.setMessageCallback(
            std::bind(&TestServer::onMessage, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
    }

    void start()
    {
        server_.start();
        LOG_INFO << "Test server started on " << server_.ipPort();
    }

private:
    void onConnection(const TcpConnectionPtr& conn)
    {
        LOG_INFO << conn->peerAddress().toIpPort() << " -> "
                 << conn->localAddress().toIpPort() << " is "
                 << (conn->connected() ? "UP" : "DOWN");

        if (!conn->connected())
        {
            // 连接断开，移除用户连接
            MutexLockGuard lock(mutex_);
            for (auto it = userConnections_.begin(); it != userConnections_.end(); )
            {
                if (it->second == conn)
                {
                    LOG_INFO << "User " << it->first << " disconnected";
                    it = userConnections_.erase(it);
                }
                else
                {
                    ++it;
                }
            }
        }
    }

    void onMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp receiveTime)
    {
        while (buf->readableBytes() >= sizeof(MessageHeader))
        {
            const MessageHeader* header = reinterpret_cast<const MessageHeader*>(buf->peek());
            size_t messageLength = header->length;

            if (buf->readableBytes() < messageLength)
            {
                break; // 消息不完整，等待更多数据
            }

            // 解析消息
            std::string data(buf->peek(), messageLength);
            buf->retrieve(messageLength);

            Message message;
            if (message.deserialize(data))
            {
                handleMessage(conn, message);
            }
            else
            {
                LOG_ERROR << "Failed to deserialize message";
            }
        }
    }

    void handleMessage(const TcpConnectionPtr& conn, const Message& message)
    {
        switch (message.header.type)
        {
            case kUserRegister:
                handleUserRegister(conn, message);
                break;

            case kUserUnregister:
                handleUserUnregister(conn, message);
                break;

            case kUserMessage:
                handleUserMessage(conn, message);
                break;

            case kGroupMessage:
                handleGroupMessage(conn, message);
                break;

            case kMessageFragment:
                handleMessageFragment(conn, message);
                break;

            case kFragmentAck:
                handleFragmentAck(conn, message);
                break;

            case kMissingFragmentsRequest:
                handleMissingFragmentsRequest(conn, message);
                break;

            case kClusterMessage:
                handleClusterMessage(conn, message);
                break;

            case kHeartbeat:
                handleHeartbeat(conn, message);
                break;

            default:
                LOG_WARN << "Received unknown message type: " << message.header.type;
                break;
        }
    }

    void handleUserRegister(const TcpConnectionPtr& conn, const Message& message)
    {
        uint32_t userId = message.header.userId;
        
        MutexLockGuard lock(mutex_);
        auto it = userConnections_.find(userId);
        if (it != userConnections_.end())
        {
            LOG_WARN << "User " << userId << " already registered, replacing old connection";
        }
        
        userConnections_[userId] = conn;
        LOG_INFO << "User " << userId << " registered successfully";

        // 回复注册成功
        sendResponse(conn, message.header.messageId, kUserRegister, "Register success");
    }

    void handleUserUnregister(const TcpConnectionPtr& conn, const Message& message)
    {
        uint32_t userId = message.header.userId;
        
        MutexLockGuard lock(mutex_);
        auto it = userConnections_.find(userId);
        if (it != userConnections_.end() && it->second == conn)
        {
            userConnections_.erase(it);
            LOG_INFO << "User " << userId << " unregistered successfully";
            sendResponse(conn, message.header.messageId, kUserUnregister, "Unregister success");
        }
        else
        {
            LOG_WARN << "User " << userId << " not found or not registered with this connection";
            sendResponse(conn, message.header.messageId, kUserUnregister, "User not found");
        }
    }

    void handleUserMessage(const TcpConnectionPtr& conn, const Message& message)
    {
        uint32_t targetUserId = message.header.groupId; // 这里简化处理，实际应该从消息中获取目标用户ID
        
        MutexLockGuard lock(mutex_);
        auto it = userConnections_.find(targetUserId);
        if (it != userConnections_.end())
        {
            // 转发消息给目标用户
            std::string data = message.serialize();
            it->second->send(data.data(), data.size());
            LOG_INFO << "Forwarded user message from " << message.header.userId 
                     << " to " << targetUserId;
        }
        else
        {
            LOG_WARN << "Target user " << targetUserId << " not found";
            sendResponse(conn, message.header.messageId, kUserMessage, "User not found");
        }
    }

    void handleGroupMessage(const TcpConnectionPtr& conn, const Message& message)
    {
        uint32_t groupId = message.header.groupId;
        LOG_INFO << "Received group message for group " << groupId 
                 << " from user " << message.header.userId;
        
        // 简化处理：打印群组消息
        LOG_INFO << "Group message content: " << message.payload;
        
        // 实际应该转发给群组所有成员
        sendResponse(conn, message.header.messageId, kGroupMessage, "Group message received");
    }

    void handleMessageFragment(const TcpConnectionPtr& conn, const Message& message)
    {
        LOG_INFO << "Received message fragment (ID: " << message.header.messageId ")";
        
        // 简化处理：直接确认收到分片
        sendFragmentAck(conn, message.header.messageId);
    }

    void handleFragmentAck(const TcpConnectionPtr& conn, const Message& message)
    {
        LOG_INFO << "Received fragment acknowledgment (ID: " << message.header.messageId ")";
    }

    void handleMissingFragmentsRequest(const TcpConnectionPtr& conn, const Message& message)
    {
        LOG_INFO << "Received missing fragments request (ID: " << message.header.messageId ")";
    }

    void handleClusterMessage(const TcpConnectionPtr& conn, const Message& message)
    {
        LOG_INFO << "Received cluster message from " << message.header.userId;
        LOG_INFO << "Cluster message content: " << message.payload;
    }

    void handleHeartbeat(const TcpConnectionPtr& conn, const Message& message)
    {
        LOG_DEBUG << "Received heartbeat from " << conn->peerAddress().toIpPort();
        
        // 回复心跳
        sendHeartbeat(conn);
    }

    void sendResponse(const TcpConnectionPtr& conn, uint32_t messageId, uint16_t type, const std::string& content)
    {
        Message message;
        message.header.type = type;
        message.header.messageId = messageId;
        message.header.userId = 0; // 服务器回复
        message.header.groupId = 0;
        message.header.timestamp = Timestamp::now().microSecondsSinceEpoch() / 1000;
        message.payload = content;

        std::string data = message.serialize();
        conn->send(data.data(), data.size());
    }

    void sendFragmentAck(const TcpConnectionPtr& conn, uint32_t messageId)
    {
        Message message;
        message.header.type = kFragmentAck;
        message.header.messageId = messageId;
        message.header.userId = 0;
        message.header.groupId = 0;
        message.header.timestamp = Timestamp::now().microSecondsSinceEpoch() / 1000;

        std::string data = message.serialize();
        conn->send(data.data(), data.size());
    }

    void sendHeartbeat(const TcpConnectionPtr& conn)
    {
        Message message;
        message.header.type = kHeartbeat;
        message.header.messageId = 0;
        message.header.userId = 0;
        message.header.groupId = 0;
        message.header.timestamp = Timestamp::now().microSecondsSinceEpoch() / 1000;

        std::string data = message.serialize();
        conn->send(data.data(), data.size());
    }
};

int main(int argc, char* argv[])
{
    Logger::setLogLevel(Logger::INFO);

    if (argc < 2)
    {
        std::cout << "Usage: " << argv[0] << " <port>" << std::endl;
        return 1;
    }

    uint16_t port = static_cast<uint16_t>(atoi(argv[1]));

    EventLoop loop;
    InetAddress listenAddr(port);
    TestServer server(&loop, listenAddr);

    server.start();
    loop.loop();

    return 0;
}
