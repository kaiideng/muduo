// Copyright 2023, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include "examples/logcollector/LogCollector.h"
#include "muduo/base/Logging.h"
#include "muduo/net/EventLoop.h"
#include <iostream>
#include <string>

using namespace muduo;
using namespace muduo::net;

// 示例转发回调函数，将日志输出到控制台
void forwardToConsole(const std::vector<LogEntry>& entries) {
  for (const LogEntry& entry : entries) {
    // 转换日志级别为字符串
    std::string levelStr;
    switch (entry.level) {
      case LogLevel::DEBUG:
        levelStr = "DEBUG";
        break;
      case LogLevel::INFO:
        levelStr = "INFO";
        break;
      case LogLevel::WARN:
        levelStr = "WARN";
        break;
      case LogLevel::ERROR:
        levelStr = "ERROR";
        break;
      case LogLevel::FATAL:
        levelStr = "FATAL";
        break;
    }

    // 输出日志信息
    std::cout << "[" << levelStr << "] "
              << "[" << entry.module << "] "
              << "[" << entry.timestamp << "] "
              << "[" << entry.content << "] "
              << "[" << std::hex << entry.crc32 << "]"
              << std::endl;
  }
}

int main(int argc, char* argv[]) {
  // 初始化日志系统
  Logger::setLogLevel(Logger::INFO);

  // 检查命令行参数
  if (argc != 2) {
    std::cerr << "Usage: " << argv[0] << " <port>" << std::endl;
    return 1;
  }

  // 解析端口号
  uint16_t port = static_cast<uint16_t>(std::stoi(argv[1]));

  // 创建事件循环
  EventLoop loop;

  // 创建日志采集器
  InetAddress listenAddr(port);
  LogCollector collector(&loop, listenAddr);

  // 设置转发回调
  collector.setForwardCallback(forwardToConsole);

  // 设置批量转发参数（可选）
  collector.setBatchSize(50);      // 每50条日志转发一次
  collector.setBatchInterval(500); // 每500毫秒转发一次

  // 启动日志采集器
  collector.start();

  // 运行事件循环
  loop.loop();

  return 0;
}
