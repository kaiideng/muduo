// Copyright 2010, Shuo Chen.  All rights reserved.
// http://code.google.com/p/muduo/
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

// Author: Shuo Chen (chenshuo at chenshuo dot com)
// Modified by: Your Name (yourname at example dot com)

#include "MessageBroker.h"
#include "muduo/net/EventLoop.h"
#include "muduo/base/Logging.h"
#include <iostream>
#include <string>

using namespace muduo;
using namespace muduo::net;

int main(int argc, char* argv[])
{
  LOG_INFO << "PID = " << getpid();
  
  if (argc < 2)
  {
    std::cerr << "Usage: " << argv[0] << " <port> [peer_broker1 peer_broker2 ...]" << std::endl;
    return 1;
  }
  
  uint16_t port = static_cast<uint16_t>(std::stoi(argv[1]));
  InetAddress listenAddr(port);
  
  EventLoop loop;
  MessageBroker broker(&loop, listenAddr);
  
  // 连接到其他代理节点
  for (int i = 2; i < argc; ++i)
  {
    broker.connectToPeerBroker(argv[i]);
  }
  
  broker.start();
  loop.loop();
  
  return 0;
}
