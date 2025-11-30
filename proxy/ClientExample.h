#ifndef CLIENTEXAMPLE_H
#define CLIENTEXAMPLE_H

#include <muduo/net/TcpClient.h>
#include <muduo/net/EventLoop.h>
#include <muduo/base/Logging.h>
#include <string>
#include <functional>

using namespace muduo;
using namespace muduo::net;

class ClientExample {
public:
    ClientExample(EventLoop* loop, const InetAddress& serverAddr);
    ~ClientExample();

    void connect();
    void disconnect();
    void sendCommand(const std::string& command);

    // 设置消息回调函数
    void setMessageCallback(const std::function<void(const std::string&)>& callback);

private:
    void onConnection(const TcpConnectionPtr& conn);
    void onMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp receiveTime);

    TcpClient client_;
    EventLoop* loop_;
    std::function<void(const std::string&)> messageCallback_;
    TcpConnectionPtr connection_;
};

#endif // CLIENTEXAMPLE_H
