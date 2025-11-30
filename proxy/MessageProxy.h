#ifndef MESSAGEPROXY_H
#define MESSAGEPROXY_H

#include <muduo/net/TcpServer.h>
#include <muduo/net/EventLoop.h>
#include <muduo/base/Logging.h>
#include <unordered_map>
#include <unordered_set>
#include <string>
#include <queue>
#include <mutex>

using namespace muduo;
using namespace muduo::net;

// 消息结构
struct Message {
    std::string id;        // 消息唯一ID
    std::string topic;     // 消息主题
    std::string content;   // 消息内容
    Timestamp timestamp;    // 发送时间戳
};

// 客户端连接上下文
struct ClientContext {
    TcpConnectionPtr conn;                     // 连接指针
    std::unordered_set<std::string> topics;   // 订阅的主题集合
    std::queue<Message> pendingMessages;      // 未送达的消息队列
    std::mutex mutex;                           // 保护pendingMessages的互斥锁
};

// 代理节点信息
struct ProxyNode {
    std::string id;         // 节点唯一ID
    InetAddress address;    // 节点地址
};

class MessageProxy {
public:
    MessageProxy(EventLoop* loop, const InetAddress& listenAddr);
    ~MessageProxy();

    void start();

private:
    // 连接回调
    void onConnection(const TcpConnectionPtr& conn);
    // 消息回调
    void onMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp receiveTime);
    // 定时器回调 - 用于清理超时消息
    void onTimer();

    // 处理客户端命令
    void handleCommand(const TcpConnectionPtr& conn, const std::string& command);
    // 订阅主题
    void subscribeTopic(const TcpConnectionPtr& conn, const std::string& topic);
    // 取消订阅主题
    void unsubscribeTopic(const TcpConnectionPtr& conn, const std::string& topic);
    // 发布消息
    void publishMessage(const Message& message);
    // 转发消息到本地客户端
    void forwardToLocalClients(const Message& message);
    // 转发消息到其他代理节点
    void forwardToProxyNodes(const Message& message);
    // 发送消息到客户端
    void sendMessageToClient(const TcpConnectionPtr& conn, const Message& message);
    // 缓存未送达的消息
    void cachePendingMessage(const TcpConnectionPtr& conn, const Message& message);
    // 重连后补发消息
    void补发PendingMessages(const TcpConnectionPtr& conn);

    TcpServer server_;
    EventLoop* loop_;

    // 客户端连接映射 (连接ID -> 客户端上下文)
    std::unordered_map<std::string, ClientContext> clients_;
    // 主题订阅映射 (主题 -> 连接ID集合)
    std::unordered_map<std::string, std::unordered_set<std::string>> topicSubscribers_;
    // 代理节点列表
    std::vector<ProxyNode> proxyNodes_;
    // 已处理的消息ID集合 (用于去重)
    std::unordered_set<std::string> processedMessages_;

    TimerId timerId_; // 清理超时消息的定时器ID
};

#endif // MESSAGEPROXY_H
