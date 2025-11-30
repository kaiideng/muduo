#ifndef GATEWAY_TCPSERVER_H
#define GATEWAY_TCPSERVER_H

#include <muduo/net/TcpServer.h>
#include <muduo/net/EventLoop.h>
#include <muduo/base/Logging.h>
#include <unordered_map>
#include <string>

class ProtocolParser;
class DataRouter;

class TcpServer {
public:
    TcpServer(muduo::net::EventLoop* loop, const muduo::net::InetAddress& listenAddr,
              ProtocolParser* parser, DataRouter* router);
    ~TcpServer();

    void start();

private:
    void onConnection(const muduo::net::TcpConnectionPtr& conn);
    void onMessage(const muduo::net::TcpConnectionPtr& conn, muduo::net::Buffer* buf, muduo::Timestamp receiveTime);
    void onWriteComplete(const muduo::net::TcpConnectionPtr& conn);

    muduo::net::TcpServer server_;
    ProtocolParser* parser_;
    DataRouter* router_;
    std::unordered_map<std::string, muduo::net::TcpConnectionPtr> connections_;
};

#endif // GATEWAY_TCPSERVER_H
