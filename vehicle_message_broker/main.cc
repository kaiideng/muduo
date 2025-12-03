// Copyright (c) 2024 Vehicle Message Broker Project
// Use of this source code is governed by a BSD-style license

#include "VehicleMessageBroker.h"
#include "muduo/base/Logging.h"
#include "muduo/net/EventLoop.h"
#include "muduo/net/InetAddress.h"
#include <iostream>
#include <string>

using namespace muduo;
using namespace muduo::net;

int main(int argc, char* argv[])
{
  // 初始化日志系统
  Logger::setLogLevel(Logger::DEBUG);
  
  LOG_INFO << "Starting Vehicle Message Broker...";
  
  // 检查命令行参数
  if (argc != 3)
  {
    std::cerr << "Usage: " << argv[0] << " <port> <thread_num>" << std::endl;
    return 1;
  }
  
  int port = std::stoi(argv[1]);
  int threadNum = std::stoi(argv[2]);
  
  LOG_INFO << "Listening on port: " << port;
  LOG_INFO << "Using thread pool with " << threadNum << " threads";
  
  // 创建事件循环
  EventLoop loop;
  
  // 创建服务器地址
  InetAddress listenAddr(port);
  
  // 创建车辆消息代理服务器
  VehicleMessageBroker broker(&loop, listenAddr, "VehicleMessageBroker");
  
  // 设置线程池大小
  broker.setThreadNum(threadNum);
  
  // 启动服务器
  broker.start();
  
  // 启动Web API服务器（使用端口号+1）
  int webApiPort = port + 1;
  broker.startWebApiServer(webApiPort);
  
  LOG_INFO << "Vehicle Message Broker started successfully on port " << port;
  LOG_INFO << "Web API server started on port " << webApiPort;
  
  // 运行事件循环
  loop.loop();
  
  return 0;
}
