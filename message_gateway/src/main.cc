// Copyright 2024, Message Gateway Team. All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include "MessageGatewayServer.h"
#include "muduo/net/EventLoop.h"
#include "muduo/base/Logging.h"
#include <iostream>
#include <string>

using namespace message_gateway;

int main(int argc, char* argv[]) {
  // 初始化日志
  muduo::Logger::setLogLevel(muduo::Logger::DEBUG);

  LOG_INFO << "Message Gateway Server starting...";

  // 解析命令行参数
  int port = 8888;
  int threadNum = 4;

  if (argc >= 2) {
    port = atoi(argv[1]);
  }

  if (argc >= 3) {
    threadNum = atoi(argv[2]);
  }

  LOG_INFO << "Listening on port " << port;
  LOG_INFO << "Using " << threadNum << " IO threads";

  // 创建事件循环
  muduo::net::EventLoop loop;
  muduo::net::InetAddress listenAddr(port);

  // 创建消息网关服务器
  MessageGatewayServer server(&loop, listenAddr, "MessageGatewayServer");

  // 设置线程数
  server.tcpServer().setThreadNum(threadNum);

  // 设置连接回调
  server.setConnectionCallback(
      [](const muduo::net::TcpConnectionPtr& conn) {
        if (conn->connected()) {
          LOG_INFO << "New connection: " << conn->name();
        } else {
          LOG_INFO << "Connection closed: " << conn->name();
        }
      });

  // 设置消息回调
  server.setMessageCallback(
      [&server](const muduo::net::TcpConnectionPtr& conn, muduo::net::Buffer* buf, muduo::Timestamp receiveTime) {
        // 处理接收到的消息
        std::string message = buf->retrieveAllAsString();
        LOG_DEBUG << "Received message from " << conn->name() << ": " << message.size() << " bytes";

        // 这里可以添加消息处理逻辑，比如解析消息类型、路由消息等

        // 暂时将消息原样返回给客户端
        conn->send(message);
      });

  // 启动服务器
  server.start();

  LOG_INFO << "Message Gateway Server started successfully";

  // 运行事件循环
  loop.loop();

  return 0;
}