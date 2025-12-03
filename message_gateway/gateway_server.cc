// Copyright 2024, Your Name. All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include "MessageGateway.h"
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
  if (argc < 3)
  {
    std::cerr << "Usage: gateway_server <listen_ip> <listen_port> [cluster_node_ip:port...]" << std::endl;
    return 1;
  }
  
  Logger::setLogLevel(Logger::INFO);
  LOG_INFO << "Message Gateway Server starting...";
  
  const char* listenIp = argv[1];
  uint16_t listenPort = static_cast<uint16_t>(std::atoi(argv[2]));
  
  EventLoop loop;
  InetAddress listenAddr(listenIp, listenPort);
  
  MessageGateway gateway(&loop, listenAddr);
  
  // 添加集群节点
  for (int i = 3; i < argc; ++i)
  {
    std::string nodeAddr = argv[i];
    size_t colonPos = nodeAddr.find(':');
    if (colonPos == std::string::npos)
    {
      LOG_WARN << "Invalid cluster node address: " << nodeAddr;
      continue;
    }
    
    std::string ip = nodeAddr.substr(0, colonPos);
    uint16_t port = static_cast<uint16_t>(std::atoi(nodeAddr.substr(colonPos + 1).c_str()));
    
    gateway.addClusterNode(InetAddress(ip, port));
  }
  
  gateway.start();
  
  LOG_INFO << "Message Gateway Server started on " << listenAddr.toIpPort();
  
  loop.loop();
  
  return 0;
}