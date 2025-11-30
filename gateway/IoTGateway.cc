#include "IoTGateway.h"
#include "ConfigParser.h"
#include <muduo/net/InetAddress.h>
#include <muduo/base/Logging.h>

IoTGateway::IoTGateway()
    : loop_(),
      parser_(),
      router_(),
      tcpServer_(nullptr),
      udpServer_(nullptr),
      initialized_(false) {
}

IoTGateway::IoTGateway(int tcpPort, int udpPort)
    : loop_(),
      parser_(),
      router_(),
      tcpServer_(nullptr),
      udpServer_(nullptr),
      initialized_(false) {
    config_.tcpPort = tcpPort;
    config_.udpPort = udpPort;
    applyConfig();
    initialized_ = true;
}

IoTGateway::IoTGateway(const std::string& configFile)
    : loop_(),
      parser_(),
      router_(),
      tcpServer_(nullptr),
      udpServer_(nullptr),
      initialized_(false) {
    init(configFile);
}

IoTGateway::~IoTGateway() {
    stop();
}

bool IoTGateway::init(const std::string& configFile) {
    if (initialized_) {
        LOG_WARN << "IoT Gateway already initialized";
        return false;
    }

    if (!loadConfig(configFile)) {
        LOG_ERROR << "Failed to load config file: " << configFile;
        return false;
    }

    applyConfig();
    initialized_ = true;
    LOG_INFO << "IoT Gateway initialized successfully";
    return true;
}

void IoTGateway::start() {
    if (!initialized_) {
        LOG_ERROR << "IoT Gateway not initialized";
        return;
    }

    if (tcpServer_) {
        tcpServer_->start();
    }

    if (udpServer_) {
        udpServer_->start();
    }

    LOG_INFO << "IoT Gateway started successfully";
    loop_.loop();
}

void IoTGateway::stop() {
    loop_.quit();
    LOG_INFO << "IoT Gateway stopped successfully";
}

DataRouter* IoTGateway::getDataRouter() {
    return &router_;
}

bool IoTGateway::loadConfig(const std::string& configFile) {
    ConfigParser parser;
    if (!parser.parse(configFile, config_)) {
        LOG_ERROR << "Failed to parse config file: " << configFile;
        return false;
    }

    LOG_INFO << "Config file loaded successfully: " << configFile;
    return true;
}

void IoTGateway::applyConfig() {
    // 创建TCP服务器
    if (config_.tcpPort > 0) {
        tcpServer_ = std::make_unique<TcpServer>(&loop_, muduo::net::InetAddress(config_.tcpPort), &parser_, &router_);
    }

    // 创建UDP服务器
    if (config_.udpPort > 0) {
        udpServer_ = std::make_unique<UdpServer>(&loop_, muduo::net::InetAddress(config_.udpPort), &parser_, &router_);
    }

    // 应用其他配置参数
    // TODO: 应用线程池大小、缓冲区大小等配置参数

    LOG_INFO << "Config applied successfully";
}
