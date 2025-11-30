// Copyright 2010, Shuo Chen.  All rights reserved.
// http://code.google.com/p/muduo/
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

// Author: Shuo Chen (chenshuo at chenshuo dot com)

#include "muduo/base/Logging.h"
#include "muduo/net/EventLoop.h"
#include "muduo/net/TcpServer.h"
#include "muduo/net/UdpServer.h"
#include "muduo/net/InetAddress.h"
#include "muduo/net/Buffer.h"

#include <iostream>
#include <unordered_map>
#include <functional>
#include <string>

using namespace muduo;
using namespace muduo::net;

// 设备数据结构
struct DeviceData {
  std::string deviceId;
  std::string data;
  Timestamp timestamp;
};

// 业务模块接口
class BusinessModule {
public:
  virtual ~BusinessModule() = default;
  virtual void processDeviceData(const DeviceData& data) = 0;
};

// 示例业务模块
class ExampleBusinessModule : public BusinessModule {
public:
  void processDeviceData(const DeviceData& data) override {
    LOG_INFO << "Processing data from device " << data.deviceId
             << ": " << data.data
             << " at " << data.timestamp.toString();
  }
};

// 协议解析器接口
class ProtocolParser {
public:
  virtual ~ProtocolParser() = default;
  virtual bool parse(const BufferPtr& buffer, DeviceData& data) = 0;
};

// 示例协议解析器（简单的设备ID+数据格式）
class ExampleProtocolParser : public ProtocolParser {
public:
  bool parse(const BufferPtr& buffer, DeviceData& data) override {
    const char* ptr = buffer->peek();
    size_t len = buffer->readableBytes();
    
    // 简单协议：设备ID（8字节）+ 数据长度（4字节大端）+ 数据
    if (len < 12) {
      return false;
    }
    
    data.deviceId.assign(ptr, 8);
    uint32_t dataLen = ::ntohl(*reinterpret_cast<const uint32_t*>(ptr + 8));
    
    if (len < 12 + dataLen) {
      return false;
    }
    
    data.data.assign(ptr + 12, dataLen);
    buffer->retrieve(12 + dataLen);
    
    return true;
  }
};

// 物联网网关
class IoTGateway {
public:
  IoTGateway(EventLoop* loop,
             const InetAddress& tcpAddr,
             const InetAddress& udpAddr)
    : loop_(loop),
      tcpServer_(loop, tcpAddr, "IoTGateway-TCP"),
      udpServer_(loop, udpAddr, "IoTGateway-UDP"),
      protocolParser_(new ExampleProtocolParser),
      businessModule_(new ExampleBusinessModule) {
    
    // 设置TCP回调
    tcpServer_.setConnectionCallback(
        std::bind(&IoTGateway::onTcpConnection, this, _1));
    tcpServer_.setMessageCallback(
        std::bind(&IoTGateway::onTcpMessage, this, _1, _2, _3));
    
    // 设置UDP回调
    udpServer_.setMessageCallback(
        std::bind(&IoTGateway::onUdpMessage, this, _1, _2, _3, _4));
    
    // 设置线程数（根据CPU核心数调整）
    tcpServer_.setThreadNum(4);
    udpServer_.setThreadNum(4);
  }
  
  void start() {
    tcpServer_.start();
    udpServer_.start();
    LOG_INFO << "IoT Gateway started on TCP " << tcpServer_.ipPort()
             << " and UDP " << udpServer_.ipPort();
  }
  
private:
  void onTcpConnection(const TcpConnectionPtr& conn) {
    if (conn->connected()) {
      LOG_INFO << "TCP connection established: " << conn->peerAddress().toIpPort();
    } else {
      LOG_INFO << "TCP connection closed: " << conn->peerAddress().toIpPort();
    }
  }
  
  void onTcpMessage(const TcpConnectionPtr& conn,
                    Buffer* buffer,
                    Timestamp receiveTime) {
    DeviceData data;
    data.timestamp = receiveTime;
    
    while (protocolParser_->parse(buffer, data)) {
      routeDeviceData(data);
    }
  }
  
  void onUdpMessage(EventLoop* loop,
                    const BufferPtr& buffer,
                    const InetAddress& peerAddr,
                    Timestamp receiveTime) {
    DeviceData data;
    data.timestamp = receiveTime;
    
    // 复制Buffer以便在解析过程中修改
    BufferPtr parseBuffer(new Buffer);
    parseBuffer->append(buffer->peek(), buffer->readableBytes());
    
    while (protocolParser_->parse(parseBuffer, data)) {
      routeDeviceData(data);
    }
  }
  
  void routeDeviceData(const DeviceData& data) {
    // 根据设备ID路由到对应的业务模块
    // 这里简单地使用一个示例业务模块
    businessModule_->processDeviceData(data);
  }
  
  EventLoop* loop_;
  TcpServer tcpServer_;
  UdpServer udpServer_;
  std::unique_ptr<ProtocolParser> protocolParser_;
  std::unique_ptr<BusinessModule> businessModule_;
};

int main(int argc, char* argv[]) {
  LOG_INFO << "IoT Gateway starting...";
  
  EventLoop loop;
  InetAddress tcpAddr(9000);  // TCP端口
  InetAddress udpAddr(9001);  // UDP端口
  
  IoTGateway gateway(&loop, tcpAddr, udpAddr);
  gateway.start();
  
  loop.loop();
  
  return 0;
}
