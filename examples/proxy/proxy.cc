// Copyright 2010, Shuo Chen.  All rights reserved.
// http://code.google.com/p/muduo/
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include "examples/proxy/MessageProxy.h"
#include "muduo/base/Logging.h"
#include "muduo/net/EventLoop.h"
#include "muduo/net/InetAddress.h"
#include <iostream>
#include <string>

using namespace muduo;
using namespace muduo::net;

int main(int argc, char* argv[])
{
  LOG_INFO << "Starting MessageProxy server...";
  
  // 解析命令行参数
  if (argc != 2)
  {
    std::cerr << "Usage: " << argv[0] << " <port>" << std::endl;
    return 1;
  }
  
  uint16_t port = static_cast<uint16_t>(atoi(argv[1]));
  
  // 创建事件循环
  EventLoop loop;
  
  // 创建服务器地址
  InetAddress listenAddr(port);
  
  // 创建消息代理服务器
  MessageProxy proxy(&loop, listenAddr);
  
  // 启动服务器
  proxy.start();
  
  // 运行事件循环
  loop.loop();
  
  return 0;
}
