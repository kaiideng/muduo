// Copyright 2024, Your Name. All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include "muduo/net/TcpClient.h"
#include "muduo/net/EventLoop.h"
#include "muduo/base/Logging.h"
#include "muduo/base/Timestamp.h"
#include <iostream>
#include <string>
#include <thread>
#include <random>

using namespace muduo;
using namespace muduo::net;

// 消息类型枚举
enum class MessageType : uint8_t {
  TEXT = 0x01,
  AUDIO = 0x02,
  VIDEO = 0x03
};

class TestClient : noncopyable {
public:
  TestClient(EventLoop* loop, const InetAddress& serverAddr, const std::string& name)
    : client_(loop, serverAddr, name),
      loop_(loop),
      messageCount_(0),
      totalBytes_(0),
      startTime_(Timestamp::now()) {
    
    client_.setConnectionCallback(
        std::bind(&TestClient::onConnection, this, std::placeholders::_1));
    client_.setMessageCallback(
        std::bind(&TestClient::onMessage, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
    client_.setWriteCompleteCallback(
        std::bind(&TestClient::onWriteComplete, this, std::placeholders::_1));
    
    client_.enableRetry();
  }
  
  void connect() {
    client_.connect();
  }
  
  void disconnect() {
    client_.disconnect();
  }
  
  void sendTextMessage(const std::string& text) {
    if (connection_) {
      std::string message;
      message.push_back(static_cast<char>(MessageType::TEXT));
      message.append(text);
      connection_->send(message);
      messageCount_++;
      totalBytes_ += message.size();
    }
  }
  
  void sendAudioData(size_t size) {
    if (connection_) {
      std::string message;
      message.push_back(static_cast<char>(MessageType::AUDIO));
      message.resize(1 + size, 'A'); // 生成音频数据
      connection_->send(message);
      messageCount_++;
      totalBytes_ += message.size();
    }
  }
  
  void sendVideoData(size_t size) {
    if (connection_) {
      std::string message;
      message.push_back(static_cast<char>(MessageType::VIDEO));
      message.resize(1 + size, 'V'); // 生成视频数据
      connection_->send(message);
      messageCount_++;
      totalBytes_ += message.size();
    }
  }
  
  void printStats() {
    double elapsed = Timestamp::now().difference(startTime_);
    LOG_INFO << "Stats - Messages: " << messageCount_ 
             << ", Bytes: " << totalBytes_ 
             << ", Elapsed: " << elapsed << "s" 
             << ", Msg/s: " << (messageCount_ / elapsed) 
             << ", MB/s: " << (totalBytes_ / elapsed / 1024 / 1024);
  }
  
private:
  void onConnection(const TcpConnectionPtr& conn) {
    LOG_INFO << "TestClient - " << conn->peerAddress().toIpPort() << " is "
             << (conn->connected() ? "UP" : "DOWN");
    
    if (conn->connected()) {
      connection_ = conn;
    } else {
      connection_.reset();
    }
  }
  
  void onMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp time) {
    std::string msg = buf->retrieveAllAsString();
    LOG_INFO << "Received " << msg.size() << " bytes from server";
  }
  
  void onWriteComplete(const TcpConnectionPtr& conn) {
    // 写完成回调
  }
  
  TcpClient client_;
  EventLoop* loop_;
  TcpConnectionPtr connection_;
  int64_t messageCount_;
  int64_t totalBytes_;
  Timestamp startTime_;
};

int main(int argc, char* argv[]) {
  LOG_INFO << "TestClient starting...";
  
  if (argc < 3) {
    std::cerr << "Usage: " << argv[0] << " <host> <port> [test_type]\n";
    std::cerr << "Test types: text, audio, video, mixed\n";
    return 1;
  }
  
  std::string host = argv[1];
  uint16_t port = static_cast<uint16_t>(atoi(argv[2]));
  std::string testType = (argc >= 4) ? argv[3] : "mixed";
  
  EventLoop loop;
  InetAddress serverAddr(host, port);
  TestClient client(&loop, serverAddr, "TestClient");
  
  client.connect();
  
  // 启动测试线程
  std::thread testThread([&client, &testType]() {
    std::this_thread::sleep_for(std::chrono::seconds(1)); // 等待连接建立
    
    std::random_device rd;
    std::mt19937 rng(rd());
    std::uniform_int_distribution<int> audioDist(100, 500); // 音频数据大小
    std::uniform_int_distribution<int> videoDist(500, 2000); // 视频数据大小
    
    int count = 0;
    while (count < 1000) { // 发送1000条测试消息
      if (testType == "text") {
        client.sendTextMessage("Test message " + std::to_string(count));
      } else if (testType == "audio") {
        client.sendAudioData(audioDist(rng));
      } else if (testType == "video") {
        client.sendVideoData(videoDist(rng));
      } else { // mixed
        // 混合发送：文本(20%)、音频(30%)、视频(50%)
        int type = count % 10;
        if (type < 2) {
          client.sendTextMessage("Mixed test message " + std::to_string(count));
        } else if (type < 5) {
          client.sendAudioData(audioDist(rng));
        } else {
          client.sendVideoData(videoDist(rng));
        }
      }
      
      count++;
      std::this_thread::sleep_for(std::chrono::milliseconds(10)); // 100 msg/s
    }
    
    client.printStats();
    LOG_INFO << "Test completed!";
  });
  
  testThread.detach();
  
  loop.loop();
  
  return 0;
}
