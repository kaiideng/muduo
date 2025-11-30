// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include "muduo/net/TcpClient.h"
#include "muduo/net/EventLoop.h"
#include "muduo/base/Logging.h"
#include "muduo/base/Timestamp.h"

#include <iostream>
#include <string>
#include <thread>
#include <chrono>

using namespace muduo;
using namespace muduo::net;

class LogClient : noncopyable {
public:
  LogClient(EventLoop* loop, const InetAddress& serverAddr)
    : client_(loop, serverAddr, "LogClient"),
      sequence_(0) {
    client_.setConnectionCallback(
        std::bind(&LogClient::onConnection, this, _1));
    client_.setMessageCallback(
        std::bind(&LogClient::onMessage, this, _1, _2, _3));
  }

  void connect() {
    client_.connect();
  }

  void disconnect() {
    client_.disconnect();
  }

  void sendLog(const std::string& module, const std::string& level, const std::string& content) {
    MutexLockGuard lock(mutex_);
    if (connected_) {
      Timestamp now = Timestamp::now();
      std::stringstream ss;
      ss << module << "|" << level << "|" << content << "|" << now.microSecondsSinceEpoch() << "|" << ++sequence_ << "\r\n";
      std::string logLine = ss.str();
      client_.connection()->send(logLine);
      LOG_INFO << "Sent log: " << logLine;
    }
  }

private:
  void onConnection(const TcpConnectionPtr& conn) {
    LOG_INFO << "LogClient - " << conn->peerAddress().toIpPort() << " -> "
             << conn->localAddress().toIpPort() << " is "
             << (conn->connected() ? "UP" : "DOWN");
    
    MutexLockGuard lock(mutex_);
    if (conn->connected()) {
      connected_ = true;
    } else {
      connected_ = false;
    }
  }

  void onMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp time) {
    // 处理服务器返回的响应（如果有的话）
    std::string response = buf->retrieveAllAsString();
    LOG_INFO << "Received response: " << response;
  }

  TcpClient client_;
  bool connected_ GUARDED_BY(mutex_) = false;
  mutable MutexLock mutex_;
  uint64_t sequence_ = 0;
};

int main(int argc, char* argv[]) {
  LOG_INFO << "LogClient starting...";
  
  if (argc != 3) {
    std::cerr << "Usage: " << argv[0] << " <server_ip> <server_port>" << std::endl;
    return 1;
  }
  
  std::string serverIp = argv[1];
  uint16_t serverPort = static_cast<uint16_t>(std::stoi(argv[2]));
  
  EventLoop loop;
  InetAddress serverAddr(serverIp, serverPort);
  LogClient client(&loop, serverAddr);
  
  client.connect();
  
  // 发送测试日志
  std::thread sender([&client]() {
    std::this_thread::sleep_for(std::chrono::seconds(1));  // 等待连接建立
    
    for (int i = 0; i < 10; ++i) {
      client.sendLog("test_module", "INFO", "This is a test log message " + std::to_string(i));
      std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
    
    // 发送不同级别的日志
    client.sendLog("test_module", "DEBUG", "This is a debug log message");
    client.sendLog("test_module", "WARN", "This is a warning log message");
    client.sendLog("test_module", "ERROR", "This is an error log message");
    
    std::this_thread::sleep_for(std::chrono::seconds(1));
    client.disconnect();
  });
  
  loop.loop();
  sender.join();
  
  return 0;
}
