// Copyright 2024, Message Gateway Team. All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include "MessageGatewayServer.h"
#include "UserGroup.h"
#include "MessageRouter.h"
#include "MessageFragmenter.h"

namespace message_gateway {

MessageGatewayServer::MessageGatewayServer(muduo::net::EventLoop* loop,
                                               const muduo::net::InetAddress& listenAddr,
                                               const std::string& nameArg)
    : tcpServer_(loop, listenAddr, nameArg),
      connectionCount_(0),
      userGroup_(new UserGroup(this)),
      messageRouter_(new MessageRouter(this)),
      messageFragmenter_(new MessageFragmenter(this)) {
  
  // 设置TCP服务器的回调
  tcpServer_.setConnectionCallback(
      std::bind(&MessageGatewayServer::onConnection, this, std::placeholders::_1));
  
  tcpServer_.setMessageCallback(
      std::bind(&MessageGatewayServer::onMessage, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
}

MessageGatewayServer::~MessageGatewayServer() {
  delete userGroup_;
  delete messageRouter_;
  delete messageFragmenter_;
}

void MessageGatewayServer::start() {
  tcpServer_.start();
}

void MessageGatewayServer::onConnection(const muduo::net::TcpConnectionPtr& conn) {
  if (conn->connected()) {
    // 新连接建立
    connectionCount_.increment();
    
    // 可以在这里添加连接初始化逻辑，比如用户认证等
  } else {
    // 连接断开
    connectionCount_.decrement();
    
    // 可以在这里添加连接清理逻辑，比如移除用户组等
  }
  
  // 调用用户自定义的连接回调
  if (connectionCallback_) {
    connectionCallback_(conn);
  }
}

void MessageGatewayServer::onMessage(const muduo::net::TcpConnectionPtr& conn, muduo::net::Buffer* buf, muduo::Timestamp receiveTime) {
  // 在这里可以添加消息预处理逻辑，比如消息解码、分片重组等
  
  // 调用用户自定义的消息回调
  if (messageCallback_) {
    messageCallback_(conn, buf, receiveTime);
  }
}

}  // namespace message_gateway