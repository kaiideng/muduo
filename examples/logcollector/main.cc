// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include "examples/logcollector/LogCollectorServer.h"
#include "muduo/base/Logging.h"
#include "muduo/net/EventLoop.h"

#include <iostream>
#include <string>

int main(int argc, char* argv[]) {
  LOG_INFO << "LogCollectorServer starting...";
  
  if (argc != 2) {
    std::cerr << "Usage: " << argv[0] << " <port>" << std::endl;
    return 1;
  }
  
  uint16_t port = static_cast<uint16_t>(std::stoi(argv[1]));
  
  EventLoop loop;
  InetAddress listenAddr(port);
  LogCollectorServer server(&loop, listenAddr);
  
  server.start();
  LOG_INFO << "LogCollectorServer started on port " << port;
  
  loop.loop();
  
  return 0;
}
