#ifndef GATEWAY_UDP_SERVER_H
#define GATEWAY_UDP_SERVER_H

#include <muduo/net/EventLoop.h>
#include <muduo/net/udp_server.h>
#include <muduo/base/Logging.h>
#include <string>

class ProtocolParser;
class DataRouter;

class UdpServer {
public:
    UdpServer(muduo::net::EventLoop* loop, const muduo::net::InetAddress& listenAddr,
              ProtocolParser* parser, DataRouter* router);
    ~UdpServer();

    void start();

private:
    void onMessage(const muduo::net::InetAddress& peerAddr, muduo::net::Buffer* buf, muduo::Timestamp receiveTime);

    muduo::net::UdpServer server_;
    ProtocolParser* parser_;
    DataRouter* router_;
};

#endif // GATEWAY_UDP_SERVER_H
