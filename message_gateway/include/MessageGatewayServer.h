// Copyright 2024, Message Gateway Team. All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#ifndef MESSAGE_GATEWAY_SERVER_H
#define MESSAGE_GATEWAY_SERVER_H

#include "muduo/net/TcpServer.h"
#include "muduo/net/EventLoop.h"
#include "muduo/base/Atomic.h"
#include <unordered_map>
#include <string>

namespace message_gateway {

class UserGroup;
class MessageRouter;
class MessageFragmenter;

///
/// 消息中转网关服务器
/// 支持20万+ TCP长连接并发，实现消息按用户分组的定向投递与跨集群路由转发
///
class MessageGatewayServer : noncopyable {
public:
  typedef std::function<void(const muduo::net::TcpConnectionPtr&)> ConnectionCallback;
  typedef std::function<void(const muduo::net::TcpConnectionPtr&, muduo::net::Buffer*, muduo::Timestamp)> MessageCallback;

  MessageGatewayServer(muduo::net::EventLoop* loop,
                        const muduo::net::InetAddress& listenAddr,
                        const std::string& nameArg);

  ~MessageGatewayServer();

  /// 启动服务器
  void start();

  /// 设置连接回调
  void setConnectionCallback(const ConnectionCallback& cb) {
    connectionCallback_ = cb;
  }

  /// 设置消息回调
  void setMessageCallback(const MessageCallback& cb) {
    messageCallback_ = cb;
  }

  /// 获取当前连接数
  int64_t getConnectionCount() const {
    return connectionCount_.get();
  }

  /// 获取用户组管理类
  UserGroup* getUserGroup() const {
    return userGroup_;
  }

  /// 获取消息路由器
  MessageRouter* getMessageRouter() const {
    return messageRouter_;
  }

  /// 获取消息分片器
  MessageFragmenter* getMessageFragmenter() const {
    return messageFragmenter_;
  }

private:
  /// 新连接建立回调
  void onConnection(const muduo::net::TcpConnectionPtr& conn);

  /// 消息接收回调
  void onMessage(const muduo::net::TcpConnectionPtr& conn, muduo::net::Buffer* buf, muduo::Timestamp receiveTime);

  muduo::net::TcpServer tcpServer_;  ///< 底层TCP服务器
  ConnectionCallback connectionCallback_;  ///< 用户自定义连接回调
  MessageCallback messageCallback_;  ///< 用户自定义消息回调

  muduo::AtomicInt64 connectionCount_;  ///< 当前连接数

  UserGroup* userGroup_;  ///< 用户组管理类
  MessageRouter* messageRouter_;  ///< 消息路由器
  MessageFragmenter* messageFragmenter_;  ///< 消息分片器
};

}  // namespace message_gateway

#endif  // MESSAGE_GATEWAY_SERVER_H