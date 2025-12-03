// Copyright 2023, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include <muduo/base/Logging.h>
#include <muduo/net/EventLoop.h>
#include <muduo/net/TcpClient.h>
#include <muduo/net/InetAddress.h>
#include <muduo/net/Buffer.h>
#include <iostream>
#include <string>
#include <thread>
#include <chrono>
#include "Message.h"

using namespace muduo;
using namespace muduo::net;
using namespace gateway;

class TestClient
{
private:
    EventLoop* loop_;
    TcpClient client_;
    uint32_t userId_;
    uint32_t messageId_;
    bool connected_;

public:
    TestClient(EventLoop* loop, const InetAddress& serverAddr, uint32_t userId)
        : loop_(loop),
          client_(loop, serverAddr, "TestClient"),
          userId_(userId),
          messageId_(0),
          connected_(false)
    {
        client_.setConnectionCallback(
            std::bind(&TestClient::onConnection, this, std::placeholders::_1));
        client_.setMessageCallback(
            std::bind(&TestClient::onMessage, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
    }

    void connect()
    {
        client_.connect();
    }

    void disconnect()
    {
        client_.disconnect();
    }

    void sendUserMessage(uint32_t targetUserId, const std::string& content)
    {
        if (!connected_)
        {
            LOG_WARN << "Not connected to server";
            return;
        }

        Message message;
        message.header.type = kUserMessage;
        message.header.messageId = ++messageId_;
        message.header.userId = userId_;
        message.header.groupId = 0;
        message.header.timestamp = Timestamp::now().microSecondsSinceEpoch() / 1000;
        message.payload = content;

        std::string data = message.serialize();
        client_.connection()->send(data.data(), data.size());

        LOG_INFO << "Sent user message from " << userId_ << " to " << targetUserId 
                 << ", content: " << content;
    }

    void sendGroupMessage(uint32_t groupId, const std::string& content)
    {
        if (!connected_)
        {
            LOG_WARN << "Not connected to server";
            return;
        }

        Message message;
        message.header.type = kGroupMessage;
        message.header.messageId = ++messageId_;
        message.header.userId = userId_;
        message.header.groupId = groupId;
        message.header.timestamp = Timestamp::now().microSecondsSinceEpoch() / 1000;
        message.payload = content;

        std::string data = message.serialize();
        client_.connection()->send(data.data(), data.size());

        LOG_INFO << "Sent group message from " << userId_ << " to group " << groupId 
                 << ", content: " << content;
    }

    void sendLargeMessage(uint32_t targetUserId, size_t size)
    {
        if (!connected_)
        {
            LOG_WARN << "Not connected to server";
            return;
        }

        // 创建大消息
        std::string largeContent(size, 'A');
        sendUserMessage(targetUserId, largeContent);
    }

private:
    void onConnection(const TcpConnectionPtr& conn)
    {
        LOG_INFO << conn->peerAddress().toIpPort() << " -> "
                 << conn->localAddress().toIpPort() << " is "
                 << (conn->connected() ? "UP" : "DOWN");

        if (conn->connected())
        {
            connected_ = true;
            // 发送用户注册消息
            registerUser();
        }
        else
        {
            connected_ = false;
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
                handleMessage(message);
            }
            else
            {
                LOG_ERROR << "Failed to deserialize message";
            }
        }
    }

    void registerUser()
    {
        Message message;
        message.header.type = kUserRegister;
        message.header.messageId = ++messageId_;
        message.header.userId = userId_;
        message.header.groupId = 0;
        message.header.timestamp = Timestamp::now().microSecondsSinceEpoch() / 1000;

        std::string data = message.serialize();
        client_.connection()->send(data.data(), data.size());

        LOG_INFO << "User " << userId_ << " registered";
    }

    void handleMessage(const Message& message)
    {
        switch (message.header.type)
        {
            case kUserMessage:
                LOG_INFO << "Received user message from " << message.header.userId 
                         << ", content: " << message.payload;
                break;

            case kGroupMessage:
                LOG_INFO << "Received group message from " << message.header.userId 
                         << " (group " << message.header.groupId << "), content: " << message.payload;
                break;

            case kMessageFragment:
                LOG_INFO << "Received message fragment (ID: " << message.header.messageId ")";
                break;

            case kFragmentAck:
                LOG_INFO << "Received fragment acknowledgment (ID: " << message.header.messageId ")";
                break;

            case kMissingFragmentsRequest:
                LOG_INFO << "Received missing fragments request (ID: " << message.header.messageId ")";
                break;

            case kHeartbeat:
                LOG_DEBUG << "Received heartbeat message";
                break;

            default:
                LOG_WARN << "Received unknown message type: " << message.header.type;
                break;
        }
    }
};

int main(int argc, char* argv[])
{
    Logger::setLogLevel(Logger::INFO);

    if (argc < 4)
    {
        std::cout << "Usage: " << argv[0] << " <server_ip> <server_port> <user_id> [test_type]" << std::endl;
        std::cout << "Test types: normal, large, group" << std::endl;
        return 1;
    }

    std::string serverIp = argv[1];
    uint16_t serverPort = static_cast<uint16_t>(atoi(argv[2]));
    uint32_t userId = static_cast<uint32_t>(atoi(argv[3]));
    std::string testType = (argc > 4) ? argv[4] : "normal";

    EventLoop loop;
    InetAddress serverAddr(serverIp, serverPort);
    TestClient client(&loop, serverAddr, userId);

    client.connect();

    // 启动事件循环线程
    std::thread loopThread([&loop]() {
        loop.loop();
    });

    // 等待连接建立
    std::this_thread::sleep_for(std::chrono::seconds(1));

    // 执行测试
    if (testType == "normal")
    {
        // 发送普通消息
        for (int i = 0; i < 10; ++i)
        {
            std::string content = "Test message " + std::to_string(i + 1);
            client.sendUserMessage(1001, content); // 发送给用户1001
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
        }
    }
    else if (testType == "large")
    {
        // 发送大消息（1MB）
        LOG_INFO << "Sending large message (1MB)...";
        client.sendLargeMessage(1001, 1024 * 1024);
    }
    else if (testType == "group")
    {
        // 发送群组消息
        for (int i = 0; i < 5; ++i)
        {
            std::string content = "Group message " + std::to_string(i + 1);
            client.sendGroupMessage(2001, content); // 发送给群组2001
            std::this_thread::sleep_for(std::chrono::milliseconds(1000));
        }
    }
    else
    {
        LOG_ERROR << "Unknown test type: " << testType;
    }

    // 等待测试完成
    std::this_thread::sleep_for(std::chrono::seconds(5));

    // 断开连接
    client.disconnect();
    loop.quit();
    loopThread.join();

    LOG_INFO << "Test completed";

    return 0;
}
