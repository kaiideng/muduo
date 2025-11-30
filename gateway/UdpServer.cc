#include "UdpServer.h"
#include "ProtocolParser.h"
#include "DataRouter.h"

UdpServer::UdpServer(muduo::net::EventLoop* loop, const muduo::net::InetAddress& listenAddr,
                       ProtocolParser* parser, DataRouter* router)
    : server_(loop, listenAddr, "IoTGatewayUdpServer"),
      parser_(parser),
      router_(router) {
    server_.setMessageCallback(std::bind(&UdpServer::onMessage, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
    server_.setThreadNum(4);
}

UdpServer::~UdpServer() {
}

void UdpServer::start() {
    server_.start();
    LOG_INFO << "IoT Gateway UDP Server started on " << server_.ipPort();
}

void UdpServer::onMessage(const muduo::net::InetAddress& peerAddr, muduo::net::Buffer* buf, muduo::Timestamp receiveTime) {
    size_t len = buf->readableBytes();
    if (len > 0) {
        std::string data(buf->peek(), len);
        DeviceData deviceData;
        if (parser_->parse(data, deviceData)) {
            router_->route(deviceData);
        } else {
            LOG_WARN << "Failed to parse UDP message from " << peerAddr.toIpPort();
        }
        buf->retrieveAll();
    }
}
