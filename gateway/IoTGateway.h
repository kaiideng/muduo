#ifndef GATEWAY_IOT_GATEWAY_H
#define GATEWAY_IOT_GATEWAY_H

#include <muduo/net/EventLoop.h>
#include "TcpServer.h"
#include "UdpServer.h"
#include "ProtocolParser.h"
#include "DataRouter.h"

class IoTGateway {
public:
    IoTGateway();
    IoTGateway(int tcpPort, int udpPort);
    IoTGateway(const std::string& configFile);
    ~IoTGateway();

    bool init(const std::string& configFile);
    void start();
    void stop();

    DataRouter* getDataRouter();

private:
    bool loadConfig(const std::string& configFile);
    void applyConfig();

    muduo::net::EventLoop loop_;
    ProtocolParser parser_;
    DataRouter router_;
    std::unique_ptr<TcpServer> tcpServer_;
    std::unique_ptr<UdpServer> udpServer_;
    GatewayConfig config_;
    bool initialized_;
};

#endif // GATEWAY_IOT_GATEWAY_H
