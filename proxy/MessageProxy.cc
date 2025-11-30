#include "MessageProxy.h"
#include <muduo/base/Thread.h>
#include <muduo/base/Atomic.h>
#include <muduo/net/Buffer.h>
#include <muduo/net/InetAddress.h>
#include <muduo/net/TcpConnection.h>
#include <muduo/net/TcpServer.h>
#include <muduo/base/Logging.h>
#include <muduo/base/TimeZone.h>
#include <muduo/base/Timestamp.h>
#include <algorithm>
#include <random>
#include <sstream>

using namespace muduo;
using namespace muduo::net;

MessageProxy::MessageProxy(EventLoop* loop, const InetAddress& listenAddr)
    : server_(loop, listenAddr, "MessageProxy"),
      loop_(loop)
{
    server_.setConnectionCallback(
        std::bind(&MessageProxy::onConnection, this, _1));
    server_.setMessageCallback(
        std::bind(&MessageProxy::onMessage, this, _1, _2, _3));

    // 设置定时器，每小时清理一次已处理的消息ID
    timerId_ = loop_->runEvery(3600.0, std::bind(&MessageProxy::onTimer, this));

    // 初始化代理节点列表（实际应用中应从配置文件或注册中心获取）
    // 这里仅作为示例
    proxyNodes_.push_back({"proxy1", InetAddress("127.0.0.1", 8889)});
    proxyNodes_.push_back({"proxy2", InetAddress("127.0.0.1", 8890)});
}

MessageProxy::~MessageProxy()
{
    loop_->cancel(timerId_);
}

void MessageProxy::start()
{
    server_.start();
    LOG_INFO << "MessageProxy started on " << server_.ipPort();
}

void MessageProxy::onConnection(const TcpConnectionPtr& conn)
{
    if (conn->connected()) {
        LOG_INFO << "New connection: " << conn->peerAddress().toIpPort();
        
        // 创建客户端上下文
        ClientContext context;
        context.conn = conn;
        clients_[conn->name()] = std::move(context);
    } else {
        LOG_INFO << "Connection closed: " << conn->peerAddress().toIpPort();
        
        // 移除客户端上下文
        auto it = clients_.find(conn->name());
        if (it != clients_.end()) {
            // 移除该客户端的所有主题订阅
            for (const auto& topic : it->second.topics) {
                auto topicIt = topicSubscribers_.find(topic);
                if (topicIt != topicSubscribers_.end()) {
                    topicIt->second.erase(conn->name());
                    // 如果主题没有订阅者了，移除该主题
                    if (topicIt->second.empty()) {
                        topicSubscribers_.erase(topicIt);
                    }
                }
            }
            clients_.erase(it);
        }
    }
}

void MessageProxy::onMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp receiveTime)
{
    while (buf->readableBytes() > 0) {
        // 读取一行命令或消息
        const char* crlf = buf->findCRLF();
        if (crlf) {
            std::string line(buf->peek(), crlf);
            buf->retrieveUntil(crlf + 2); // 跳过CRLF
            handleCommand(conn, line);
        } else {
            // 没有找到完整的行，等待更多数据
            break;
        }
    }
}

void MessageProxy::onTimer()
{
    // 清理已处理的消息ID，只保留最近24小时的
    processedMessages_.clear();
    LOG_INFO << "Cleaned up processed messages.";
}

void MessageProxy::handleCommand(const TcpConnectionPtr& conn, const std::string& command)
{
    std::istringstream iss(command);
    std::string cmd;
    iss >> cmd;

    if (cmd == "SUBSCRIBE") {
        std::string topic;
        iss >> topic;
        if (!topic.empty()) {
            subscribeTopic(conn, topic);
        }
    } else if (cmd == "UNSUBSCRIBE") {
        std::string topic;
        iss >> topic;
        if (!topic.empty()) {
            unsubscribeTopic(conn, topic);
        }
    } else if (cmd == "PUBLISH") {
        std::string id, topic, content;
        iss >> id >> topic;
        // 读取剩余的所有内容作为消息内容
        std::getline(iss, content);
        if (!id.empty() && !topic.empty() && !content.empty()) {
            // 移除content开头的空格
            if (!content.empty() && content[0] == ' ') {
                content = content.substr(1);
            }
            Message message;
            message.id = id;
            message.topic = topic;
            message.content = content;
            message.timestamp = Timestamp::now();
            publishMessage(message);
        }
    } else {
        LOG_WARN << "Unknown command: " << cmd;
    }
}

void MessageProxy::subscribeTopic(const TcpConnectionPtr& conn, const std::string& topic)
{
    auto it = clients_.find(conn->name());
    if (it != clients_.end()) {
        // 添加主题到客户端的订阅列表
        it->second.topics.insert(topic);
        // 添加客户端到主题的订阅者列表
        topicSubscribers_[topic].insert(conn->name());
        
        LOG_INFO << "Client " << conn->name() << " subscribed to topic " << topic;
        
        // 重连后补发未送达的消息
        补发PendingMessages(conn);
    }
}

void MessageProxy::unsubscribeTopic(const TcpConnectionPtr& conn, const std::string& topic)
{
    auto it = clients_.find(conn->name());
    if (it != clients_.end()) {
        // 从客户端的订阅列表中移除主题
        it->second.topics.erase(topic);
        // 从主题的订阅者列表中移除客户端
        auto topicIt = topicSubscribers_.find(topic);
        if (topicIt != topicSubscribers_.end()) {
            topicIt->second.erase(conn->name());
            // 如果主题没有订阅者了，移除该主题
            if (topicIt->second.empty()) {
                topicSubscribers_.erase(topicIt);
            }
        }
        
        LOG_INFO << "Client " << conn->name() << " unsubscribed from topic " << topic;
    }
}

void MessageProxy::publishMessage(const Message& message)
{
    // 检查是否已经处理过该消息（去重）
    if (processedMessages_.count(message.id) > 0) {
        LOG_INFO << "Duplicate message ignored: " << message.id;
        return;
    }

    // 标记消息为已处理
    processedMessages_.insert(message.id);

    LOG_INFO << "Publishing message: id=" << message.id << ", topic=" << message.topic;

    // 转发消息到本地客户端
    forwardToLocalClients(message);

    // 转发消息到其他代理节点
    forwardToProxyNodes(message);
}

void MessageProxy::forwardToLocalClients(const Message& message)
{
    auto topicIt = topicSubscribers_.find(message.topic);
    if (topicIt != topicSubscribers_.end()) {
        // 遍历该主题的所有订阅者
        for (const auto& clientId : topicIt->second) {
            auto clientIt = clients_.find(clientId);
            if (clientIt != clients_.end()) {
                const TcpConnectionPtr& conn = clientIt->second.conn;
                if (conn->connected()) {
                    // 客户端已连接，直接发送消息
                    sendMessageToClient(conn, message);
                } else {
                    // 客户端未连接，缓存消息
                    cachePendingMessage(conn, message);
                }
            }
        }
    }
}

void MessageProxy::forwardToProxyNodes(const Message& message)
{
    // 这里简化处理，实际应用中应根据主题的哈希值选择对应的代理节点
    // 以实现负载均衡和消息路由
    for (const auto& node : proxyNodes_) {
        // 实际应用中应建立与其他代理节点的连接，并发送消息
        // 这里仅作为示例，不实现具体的网络通信
        LOG_INFO << "Forwarding message to proxy node " << node.id << ": " << message.id;
    }
}

void MessageProxy::sendMessageToClient(const TcpConnectionPtr& conn, const Message& message)
{
    // 构造消息格式：MESSAGE <id> <topic> <content>
    std::ostringstream oss;
    oss << "MESSAGE " << message.id << " " << message.topic << " " << message.content << "\r\n";
    std::string msg = oss.str();

    // 发送消息
    conn->send(msg);

    LOG_INFO << "Sent message to client " << conn->name() << ": " << message.id;
}

void MessageProxy::cachePendingMessage(const TcpConnectionPtr& conn, const Message& message)
{
    auto it = clients_.find(conn->name());
    if (it != clients_.end()) {
        std::lock_guard<std::mutex> lock(it->second.mutex);
        // 缓存消息，最多缓存1000条
        if (it->second.pendingMessages.size() < 1000) {
            it->second.pendingMessages.push(message);
            LOG_INFO << "Cached pending message for client " << conn->name() << ": " << message.id;
        } else {
            // 缓存已满，丢弃最早的消息
            it->second.pendingMessages.pop();
            it->second.pendingMessages.push(message);
            LOG_WARN << "Pending messages cache full for client " << conn->name() << ", dropped oldest message";
        }
    }
}

void MessageProxy::补发PendingMessages(const TcpConnectionPtr& conn)
{
    auto it = clients_.find(conn->name());
    if (it != clients_.end() && conn->connected()) {
        std::lock_guard<std::mutex> lock(it->second.mutex);
        // 补发所有未送达的消息
        while (!it->second.pendingMessages.empty()) {
            const Message& message = it->second.pendingMessages.front();
            sendMessageToClient(conn, message);
            it->second.pendingMessages.pop();
        }
        LOG_INFO << "补发所有未送达的消息 to client " << conn->name();
    }
}
