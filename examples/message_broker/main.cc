// Copyright 2010, Shuo Chen.  All rights reserved.
// http://code.google.com/p/muduo/
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

// Author: Shuo Chen (chenshuo at chenshuo dot com)
// Modified by: Your Name

#include "MessageBroker.h"
#include "muduo/base/Logging.h"
#include "muduo/net/EventLoop.h"
#include "muduo/net/InetAddress.h"
#include <iostream>
#include <string>
#include <cstdlib>

using namespace muduo;
using namespace muduo::net;

int main(int argc, char* argv[])
{
  LOG_INFO << "pid = " << getpid();

  if (argc != 3)
  {
    std::cerr << "Usage: " << argv[0] << " <broker_id> <port>" << std::endl;
    return 1;
  }

  std::string brokerId = argv[1];
  uint16_t port = static_cast<uint16_t>(atoi(argv[2]));

  EventLoop loop;
  InetAddress listenAddr(port);
  MessageBroker broker(&loop, listenAddr, brokerId);

  // 设置线程数，根据CPU核心数自动调整
  int numThreads = std::thread::hardware_concurrency();
  if (numThreads == 0)
  {
    numThreads = 4; // 默认4个线程
  }
  broker.server().setThreadNum(numThreads);

  broker.start();
  loop.loop();

  return 0;
}
