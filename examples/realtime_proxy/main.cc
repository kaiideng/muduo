// Copyright 2024, Trae AI.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

// Author: Trae AI (traeai@traeai.com)

#include "RealtimeProxy.h"
#include "muduo/base/Logging.h"
#include "muduo/net/EventLoop.h"
#include <iostream>
#include <string>

using namespace muduo;
using namespace muduo::net;

int main(int argc, char* argv[]) {
  // 初始化日志
  Logger::setLogLevel(Logger::INFO);
  Logger::setLogFile("realtime_proxy.log");
  
  // 解析命令行参数
  uint16_t port = 8888;
  int thread_num = 4;
  
  if (argc >= 2) {
    port = static_cast<uint16_t>(std::stoi(argv[1]));
  }
  
  if (argc >= 3) {
    thread_num = std::stoi(argv[2]);
  }
  
  LOG_INFO << "Realtime proxy server starting on port " << port;
  LOG_INFO << "Using " << thread_num << " worker threads";
  
  // 创建事件循环
  EventLoop loop;
  
  // 创建服务器地址
  InetAddress listen_addr(port);
  
  // 创建代理服务器
  RealtimeProxy proxy(&loop, listen_addr, "RealtimeProxy");
  
  // 设置线程数
  proxy.setThreadNum(thread_num);
  
  // 启动服务器
  proxy.start();
  
  // 运行事件循环
  loop.loop();
  
  return 0;
}
