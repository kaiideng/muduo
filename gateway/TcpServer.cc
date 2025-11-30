#include "TcpServer.h"
#include "ProtocolParser.h"
#include "DataRouter.h"

TcpServer::TcpServer(muduo::net::EventLoop* loop, const muduo::net::InetAddress& listenAddr,
                       ProtocolParser* parser, DataRouter* router)
    : server_(loop, listenAddr, "IoTGatewayTcpServer"),
      parser_(parser),
      router_(router) {
    server_.setConnectionCallback(std::bind(&TcpServer::onConnection, this, std::placeholders::_1));
    server_.setMessageCallback(std::bind(&TcpServer::onMessage, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
    server_.setWriteCompleteCallback(std::bind(&TcpServer::onWriteComplete, this, std::placeholders::_1));
    server_.setThreadNum(4);
}

TcpServer::~TcpServer() {
}

void TcpServer::start() {
    server_.start();
    LOG_INFO << "IoT Gateway TCP Server started on " << server_.ipPort();
}

void TcpServer::onConnection(const muduo::net::TcpConnectionPtr& conn) {
    if (conn->connected()) {
        LOG_INFO << "TCP Connection established: " << conn->peerAddress().toIpPort();
        connections_[conn->name()] = conn;
    } else {
        LOG_INFO << "TCP Connection closed: " << conn->peerAddress().toIpPort();
        connections_.erase(conn->name());
    }
}

void TcpServer::onMessage(const muduo::net::TcpConnectionPtr& conn, muduo::net::Buffer* buf, muduo::Timestamp receiveTime) {
    size_t len = buf->readableBytes();
    if (len > 0) {
        std::string data(buf->peek(), len);
        DeviceData deviceData;
        if (parser_->parse(data, deviceData)) {
            router_->route(deviceData);
        } else {
            LOG_WARN << "Failed to parse TCP message from " << conn->peerAddress().toIpPort();
        }
        buf->retrieveAll();
    }
}

void TcpServer::onWriteComplete(const muduo::net::TcpConnectionPtr& conn) {
    LOG_DEBUG << "TCP Write complete for connection: " << conn->name();
}
