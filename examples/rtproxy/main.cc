#include "examples/rtproxy/RtProxyServer.h"
#include "examples/rtproxy/Monitor.h"
#include "muduo/base/Logging.h"
#include "muduo/net/EventLoop.h"
#include "muduo/net/InetAddress.h"
#include <iostream>
#include <string>
#include <cstdlib>

using namespace muduo;
using namespace muduo::net;

int main(int argc, char* argv[]) {
  // 初始化日志系统
  Logger::setLogLevel(Logger::INFO);
  
  // 解析命令行参数
  uint16_t port = 8888;
  int threadNum = 4;
  
  if (argc > 1) {
    port = static_cast<uint16_t>(atoi(argv[1]));
  }
  
  if (argc > 2) {
    threadNum = atoi(argv[2]);
  }
  
  LOG_INFO << "RtProxyServer starting on port " << port 
           << " with " << threadNum << " worker threads";
  
  // 创建事件循环
  EventLoop loop;
  
  // 创建服务器地址
  InetAddress listenAddr(port);
  
  // 创建实时通信代理服务器
  RtProxyServer server(&loop, listenAddr, threadNum);
  
  // 启动监控
  Monitor::instance().start(&loop, 5); // 每5秒生成一次监控报告
  
  // 启动服务器
  server.start();
  
  // 运行事件循环
  loop.loop();
  
  return 0;
}
