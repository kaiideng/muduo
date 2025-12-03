// Copyright (c) 2024 Vehicle Message Broker Project
// Use of this source code is governed by a BSD-style license

#include "muduo/net/TcpClient.h"
#include "muduo/base/Logging.h"
#include "muduo/net/EventLoop.h"
#include "muduo/net/InetAddress.h"
#include "MessageCompressor.h"
#include <iostream>
#include <string>
#include <chrono>
#include <thread>

using namespace muduo;
using namespace muduo::net;

class TestClient
{
public:
  TestClient(EventLoop* loop, const InetAddress& serverAddr)
    : client_(loop, serverAddr, "TestClient"),
      messageCompressor_()
  {
    client_.setConnectionCallback(
        std::bind(&TestClient::onConnection, this, _1));
    client_.setMessageCallback(
        std::bind(&TestClient::onMessage, this, _1, _2, _3));
  }
  
  void connect()
  {
    client_.connect();
  }
  
  void disconnect()
  {
    client_.disconnect();
  }
  
  void sendMessage(const string& message)
  {
    if (connection_ && connection_->connected())
    {
      // 压缩消息
      string compressedMessage;
      if (messageCompressor_.compress(message, compressedMessage))
      {
        LOG_DEBUG << "Message compressed: " << message.size() << " bytes -> " << compressedMessage.size() << " bytes";
      }
      else
      {
        LOG_ERROR << "Failed to compress message, using original message";
        compressedMessage = message;
      }
      
      LOG_INFO << "Sending message (size=" << compressedMessage.size() << "): " << message;
      connection_->send(compressedMessage);
    }
  }
  
private:
  void onConnection(const TcpConnectionPtr& conn)
  {
    if (conn->connected())
    {
      LOG_INFO << "TestClient connected to server";
      connection_ = conn;
      
      // 连接成功后发送测试消息
      sendMessage("Hello from TestClient!");
    }
    else
    {
      LOG_INFO << "TestClient disconnected from server";
      connection_.reset();
    }
  }
  
  void onMessage(const TcpConnectionPtr& conn, 
                 Buffer* buf, 
                 Timestamp receiveTime)
  {
    // 读取压缩的响应
    string compressedMessage(buf->retrieveAllAsString());
    LOG_INFO << "Received compressed response (size=" << compressedMessage.size() << ")";
    
    // 解压缩响应
    string message;
    if (messageCompressor_.decompress(compressedMessage, message))
    {
      LOG_DEBUG << "Response decompressed: " << compressedMessage.size() << " bytes -> " << message.size() << " bytes";
    }
    else
    {
      LOG_ERROR << "Failed to decompress response, using original message";
      message = compressedMessage;
    }
    
    LOG_INFO << "TestClient received message: " << message;
  }
  
  TcpClient client_;
  TcpConnectionPtr connection_;
  MessageCompressor messageCompressor_;
};

int main(int argc, char* argv[])
{
  // 初始化日志系统
  Logger::setLogLevel(Logger::DEBUG);
  
  LOG_INFO << "Starting TestClient...";
  
  // 检查命令行参数
  if (argc != 3)
  {
    std::cerr << "Usage: " << argv[0] << " <server_ip> <server_port>" << std::endl;
    return 1;
  }
  
  string serverIp = argv[1];
  int serverPort = std::stoi(argv[2]);
  
  LOG_INFO << "Connecting to server: " << serverIp << ":" << serverPort;
  
  // 创建事件循环
  EventLoop loop;
  
  // 创建服务器地址
  InetAddress serverAddr(serverIp, serverPort);
  
  // 创建测试客户端
  TestClient client(&loop, serverAddr);
  
  // 连接到服务器
  client.connect();
  
  // 运行事件循环
  // 同时，每隔5秒发送一条测试消息
  std::thread senderThread([&client]() {
    while (true)
    {
      std::this_thread::sleep_for(std::chrono::seconds(5));
      client.sendMessage("Test message from client...");
    }
  });
  
  loop.loop();
  
  // 等待发送线程结束
  senderThread.join();
  
  return 0;
}
