#include "ClientExample.h"
#include <muduo/base/Logging.h>
#include <muduo/net/Buffer.h>
#include <muduo/net/InetAddress.h>
#include <muduo/net/TcpConnection.h>
#include <muduo/net/TcpClient.h>
#include <iostream>
#include <sstream>

using namespace muduo;
using namespace muduo::net;

ClientExample::ClientExample(EventLoop* loop, const InetAddress& serverAddr)
    : client_(loop, serverAddr, "MessageProxyClient"),
      loop_(loop)
{
    client_.setConnectionCallback(
        std::bind(&ClientExample::onConnection, this, _1));
    client_.setMessageCallback(
        std::bind(&ClientExample::onMessage, this, _1, _2, _3));
}

ClientExample::~ClientExample()
{
}

void ClientExample::connect()
{
    client_.connect();
}

void ClientExample::disconnect()
{
    if (connection_) {
        connection_->shutdown();
    }
}

void ClientExample::sendCommand(const std::string& command)
{
    if (connection_ && connection_->connected()) {
        std::string msg = command + "\r\n";
        connection_->send(msg);
        LOG_INFO << "Sent command: " << command;
    } else {
        LOG_WARN << "Cannot send command: not connected to server";
    }
}

void ClientExample::setMessageCallback(const std::function<void(const std::string&)>& callback)
{
    messageCallback_ = callback;
}

void ClientExample::onConnection(const TcpConnectionPtr& conn)
{
    if (conn->connected()) {
        LOG_INFO << "Connected to server: " << conn->peerAddress().toIpPort();
        connection_ = conn;
    } else {
        LOG_INFO << "Disconnected from server: " << conn->peerAddress().toIpPort();
        connection_.reset();
    }
}

void ClientExample::onMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp receiveTime)
{
    while (buf->readableBytes() > 0) {
        // 读取一行消息
        const char* crlf = buf->findCRLF();
        if (crlf) {
            std::string line(buf->peek(), crlf);
            buf->retrieveUntil(crlf + 2); // 跳过CRLF

            // 处理接收到的消息
            if (!line.empty()) {
                LOG_INFO << "Received message: " << line;
                if (messageCallback_) {
                    messageCallback_(line);
                }
            }
        } else {
            // 没有找到完整的行，等待更多数据
            break;
        }
    }
}
