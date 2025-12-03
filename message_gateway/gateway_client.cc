// Copyright 2024, Your Name. All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include "MessageGateway.h"
#include "muduo/base/Logging.h"
#include "muduo/net/EventLoop.h"
#include "muduo/net/InetAddress.h"
#include "muduo/net/TcpClient.h"

#include <iostream>
#include <string>
#include <cstdlib>
#include <thread>
#include <chrono>

using namespace muduo;
using namespace muduo::net;

class GatewayClient : noncopyable
{
public:
  GatewayClient(EventLoop* loop, const InetAddress& serverAddr, uint64_t userId)
    : loop_(loop),
      client_(loop, serverAddr, "GatewayClient"),
      userId_(userId),
      messageId_(0)
  {
    client_.setConnectionCallback(
      std::bind(&GatewayClient::onConnection, this, std::placeholders::_1));
    client_.setMessageCallback(
      std::bind(&GatewayClient::onMessage, this, std::placeholders::_1, 
                std::placeholders::_2, std::placeholders::_3));
  }
  
  void connect()
  {
    client_.connect();
  }
  
  void disconnect()
  {
    client_.disconnect();
  }
  
  void sendMessage(uint32_t groupId, const std::string& data)
  {
    if (connection_ && connection_->connected())
    {
      // 分片发送消息
      size_t totalSize = data.size();
      size_t fragmentCount = (totalSize + kMaxFragmentSize - 1) / kMaxFragmentSize;
      
      for (size_t i = 0; i < fragmentCount; ++i)
      {
        MessageFragment fragment;
        fragment.header.messageId = ++messageId_;
        fragment.header.totalLength = static_cast<uint32_t>(totalSize);
        fragment.header.fragmentCount = static_cast<uint32_t>(fragmentCount);
        fragment.header.fragmentIndex = static_cast<uint32_t>(i);
        fragment.header.userId = userId_;
        fragment.header.groupId = groupId;
        fragment.header.flags = 0;
        
        size_t start = i * kMaxFragmentSize;
        size_t end = std::min(start + kMaxFragmentSize, totalSize);
        fragment.data = data.substr(start, end - start);
        
        Buffer buf;
        serializeMessageFragment(fragment, &buf);
        connection_->send(&buf);
        
        LOG_INFO << "Sent fragment " << i + 1 << "/" << fragmentCount 
                 << " for message " << messageId_ 
                 << " size: " << fragment.data.size();
      }
    }
  }
  
private:
  void onConnection(const TcpConnectionPtr& conn)
  {
    if (conn->connected())
    {
      LOG_INFO << "Connected to server: " << conn->peerAddress().toIpPort();
      connection_ = conn;
      
      // 发送测试消息
      std::string testData = "Hello, Message Gateway! This is a test message.";
      sendMessage(0, testData); // 单播
      sendMessage(1001, testData); // 组播
    }
    else
    {
      LOG_INFO << "Disconnected from server";
      connection_.reset();
    }
  }
  
  void onMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp receiveTime)
  {
    MessageFragment fragment;
    while (parseMessageFragment(buf, &fragment))
    {
      LOG_INFO << "Received fragment " << fragment.header.fragmentIndex + 1 
               << "/" << fragment.header.fragmentCount 
               << " for message " << fragment.header.messageId;
    }
  }
  
  bool parseMessageFragment(Buffer* buf, MessageFragment* fragment)
  {
    if (buf->readableBytes() < kMessageHeaderSize)
    {
      return false;
    }
    
    const char* headerData = buf->peek();
    MessageHeader header;
    
    header.messageId = sockets::networkToHost32(*reinterpret_cast<const uint32_t*>(headerData));
    header.totalLength = sockets::networkToHost32(*reinterpret_cast<const uint32_t*>(headerData + 4));
    header.fragmentCount = sockets::networkToHost32(*reinterpret_cast<const uint32_t*>(headerData + 8));
    header.fragmentIndex = sockets::networkToHost32(*reinterpret_cast<const uint32_t*>(headerData + 12));
    header.userId = sockets::networkToHost64(*reinterpret_cast<const uint64_t*>(headerData + 16));
    header.groupId = sockets::networkToHost32(*reinterpret_cast<const uint32_t*>(headerData + 24));
    header.flags = sockets::networkToHost32(*reinterpret_cast<const uint32_t*>(headerData + 28));
    
    size_t fragmentSize = header.totalLength / header.fragmentCount;
    if (header.fragmentIndex == header.fragmentCount - 1)
    {
      fragmentSize = header.totalLength % header.fragmentCount;
    }
    
    if (buf->readableBytes() < kMessageHeaderSize + fragmentSize)
    {
      return false;
    }
    
    fragment->header = header;
    fragment->data.assign(buf->peek() + kMessageHeaderSize, fragmentSize);
    buf->retrieve(kMessageHeaderSize + fragmentSize);
    
    return true;
  }
  
  void serializeMessageFragment(const MessageFragment& fragment, Buffer* buf)
  {
    uint32_t messageId = sockets::hostToNetwork32(fragment.header.messageId);
    uint32_t totalLength = sockets::hostToNetwork32(fragment.header.totalLength);
    uint32_t fragmentCount = sockets::hostToNetwork32(fragment.header.fragmentCount);
    uint32_t fragmentIndex = sockets::hostToNetwork32(fragment.header.fragmentIndex);
    uint64_t userId = sockets::hostToNetwork64(fragment.header.userId);
    uint32_t groupId = sockets::hostToNetwork32(fragment.header.groupId);
    uint32_t flags = sockets::hostToNetwork32(fragment.header.flags);
    
    buf->append(reinterpret_cast<const char*>(&messageId), 4);
    buf->append(reinterpret_cast<const char*>(&totalLength), 4);
    buf->append(reinterpret_cast<const char*>(&fragmentCount), 4);
    buf->append(reinterpret_cast<const char*>(&fragmentIndex), 4);
    buf->append(reinterpret_cast<const char*>(&userId), 8);
    buf->append(reinterpret_cast<const char*>(&groupId), 4);
    buf->append(reinterpret_cast<const char*>(&flags), 4);
    
    buf->append(fragment.data);
  }
  
  EventLoop* loop_;
  TcpClient client_;
  TcpConnectionPtr connection_;
  uint64_t userId_;
  uint32_t messageId_;
};

int main(int argc, char* argv[])
{
  if (argc < 4)
  {
    std::cerr << "Usage: gateway_client <server_ip> <server_port> <user_id>" << std::endl;
    return 1;
  }
  
  Logger::setLogLevel(Logger::INFO);
  LOG_INFO << "Gateway Client starting...";
  
  const char* serverIp = argv[1];
  uint16_t serverPort = static_cast<uint16_t>(std::atoi(argv[2]));
  uint64_t userId = static_cast<uint64_t>(std::atoi(argv[3]));
  
  EventLoop loop;
  InetAddress serverAddr(serverIp, serverPort);
  
  GatewayClient client(&loop, serverAddr, userId);
  client.connect();
  
  // 运行一段时间后退出
  std::thread timer([&loop]() {
    std::this_thread::sleep_for(std::chrono::seconds(10));
    loop.quit();
  });
  
  loop.loop();
  timer.join();
  
  return 0;
}