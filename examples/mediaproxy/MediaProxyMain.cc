// Copyright 2024, Your Name. All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include "MediaProxy.h"
#include "MonitorServer.h"
#include "muduo/base/Logging.h"
#include "muduo/net/EventLoop.h"
#include <iostream>
#include <string>
#include <thread>

using namespace muduo;
using namespace muduo::net;

int main(int argc, char* argv[]) {
  LOG_INFO << "MediaProxy starting...";
  
  // 解析命令行参数
  ProxyConfig config;
  
  if (argc >= 2) {
    config.listenPort = static_cast<uint16_t>(atoi(argv[1]));
  }
  if (argc >= 3) {
    config.upstreamHost = argv[2];
  }
  if (argc >= 4) {
    config.upstreamPort = static_cast<uint16_t>(atoi(argv[3]));
  }
  if (argc >= 5) {
    config.fragmentSize = static_cast<size_t>(atoi(argv[4]));
  }
  if (argc >= 6) {
    config.threadPoolSize = atoi(argv[5]);
  }
  
  LOG_INFO << "Configuration:";
  LOG_INFO << "  Listen Port: " << config.listenPort;
  LOG_INFO << "  Upstream Host: " << config.upstreamHost;
  LOG_INFO << "  Upstream Port: " << config.upstreamPort;
  LOG_INFO << "  Fragment Size: " << config.fragmentSize;
  LOG_INFO << "  Thread Pool Size: " << config.threadPoolSize;
  LOG_INFO << "  Retransmit Timeout: " << config.retransmitTimeoutMs << "ms";
  LOG_INFO << "  Max Retransmit Attempts: " << config.maxRetransmitAttempts;
  
  EventLoop loop;
  MediaProxy proxy(&loop, config);
  
  proxy.start();
  
  // 启动监控服务器
  MonitorServer monitor(&loop, 8080, &proxy);
  monitor.start();
  
  LOG_INFO << "MediaProxy is running on port " << config.listenPort;
  LOG_INFO << "Monitor server is running on port 8080";
  LOG_INFO << "Access http://localhost:8080 to view monitor";
  
  loop.loop();
  
  return 0;
}
