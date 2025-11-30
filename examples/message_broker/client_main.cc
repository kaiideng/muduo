// Copyright 2010, Shuo Chen.  All rights reserved.
// http://code.google.com/p/muduo/
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

// Author: Shuo Chen (chenshuo at chenshuo dot com)
// Modified by: Your Name (yourname at example dot com)

#include "muduo/net/TcpClient.h"
#include "muduo/net/EventLoop.h"
#include "muduo/base/Logging.h"
#include <iostream>
#include <string>
#include <thread>
#include <chrono>

using namespace muduo;
using namespace muduo::net;

class MessageClient : noncopyable
{
public:
  MessageClient(EventLoop* loop, const InetAddress& serverAddr)
    : client_(loop, serverAddr, "MessageClient"),
      connected_(false)
  {
    client_.setConnectionCallback(
        std::bind(&MessageClient::onConnection, this, _1));
    client_.setMessageCallback(
        std::bind(&MessageClient::onMessage, this, _1, _2, _3));
  }

  void connect()
  {
    client_.connect();
  }

  void subscribe(const std::string& topic)
  {
    if (connected_)
    {
      std::string data = "SUBSCRIBE|" + topic + "\r\n";
      client_.connection()->send(data);
      LOG_INFO << "Subscribed to topic: " << topic;
    }
  }

  void unsubscribe(const std::string& topic)
  {
    if (connected_)
    {
      std::string data = "UNSUBSCRIBE|" + topic + "\r\n";
      client_.connection()->send(data);
      LOG_INFO << "Unsubscribed from topic: " << topic;
    }
  }

  void publish(const std::string& topic, const std::string& message)
  {
    if (connected_)
    {
      std::string data = "PUBLISH|" + topic + "|" + message + "\r\n";
      client_.connection()->send(data);
      LOG_INFO << "Published message to topic: " << topic << ", message: " << message;
    }
  }

private:
  void onConnection(const TcpConnectionPtr& conn)
  {
    if (conn->connected())
    {
      LOG_INFO << "Connected to server: " << conn->peerAddress().toIpPort();
      connected_ = true;
    }
    else
    {
      LOG_INFO << "Disconnected from server: " << conn->peerAddress().toIpPort();
      connected_ = false;
    }
  }

  void onMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp time)
  {
    while (buf->readableBytes() > 0)
    {
      const char* crlf = buf->findCRLF();
      if (crlf == nullptr)
      {
        break;
      }
      
      std::string data(buf->peek(), crlf - buf->peek());
      buf->retrieveUntil(crlf + 2);
      
      // 解析服务器发送的消息
      size_t firstPipe = data.find('|');
      if (firstPipe != std::string::npos && data.substr(0, firstPipe) == "PUBLISH")
      {
        size_t secondPipe = data.find('|', firstPipe + 1);
        if (secondPipe != std::string::npos)
        {
          std::string topic = data.substr(firstPipe + 1, secondPipe - firstPipe - 1);
          std::string message = data.substr(secondPipe + 1);
          LOG_INFO << "Received message from topic: " << topic << ", message: " << message;
        }
      }
    }
  }

  TcpClient client_;
  bool connected_;
};

int main(int argc, char* argv[])
{
  LOG_INFO << "PID = " << getpid();
  
  if (argc != 3)
  {
    std::cerr << "Usage: " << argv[0] << " <server_ip> <server_port>" << std::endl;
    return 1;
  }
  
  std::string serverIp = argv[1];
  uint16_t serverPort = static_cast<uint16_t>(std::stoi(argv[2]));
  InetAddress serverAddr(serverIp, serverPort);
  
  EventLoop loop;
  MessageClient client(&loop, serverAddr);
  client.connect();
  
  // 启动一个线程处理用户输入
  std::thread inputThread([&client]() {
    std::string line;
    while (std::getline(std::cin, line))
    {
      if (line.empty())
      {
        continue;
      }
      
      size_t firstSpace = line.find(' ');
      if (firstSpace == std::string::npos)
      {
        std::cerr << "Invalid command format. Use: subscribe <topic>, unsubscribe <topic>, or publish <topic> <message>" << std::endl;
        continue;
      }
      
      std::string cmd = line.substr(0, firstSpace);
      if (cmd == "subscribe")
      {
        std::string topic = line.substr(firstSpace + 1);
        client.subscribe(topic);
      }
      else if (cmd == "unsubscribe")
      {
        std::string topic = line.substr(firstSpace + 1);
        client.unsubscribe(topic);
      }
      else if (cmd == "publish")
      {
        size_t secondSpace = line.find(' ', firstSpace + 1);
        if (secondSpace == std::string::npos)
        {
          std::cerr << "Invalid publish command format. Use: publish <topic> <message>" << std::endl;
          continue;
        }
        std::string topic = line.substr(firstSpace + 1, secondSpace - firstSpace - 1);
        std::string message = line.substr(secondSpace + 1);
        client.publish(topic, message);
      }
      else
      {
        std::cerr << "Unknown command. Use: subscribe, unsubscribe, or publish" << std::endl;
      }
    }
  });
  
  loop.loop();
  inputThread.join();
  
  return 0;
}
