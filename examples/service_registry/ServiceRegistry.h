// Copyright 2024, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#ifndef MUDUO_EXAMPLES_SERVICE_REGISTRY_SERVICEREGISTRY_H
#define MUDUO_EXAMPLES_SERVICE_REGISTRY_SERVICEREGISTRY_H

#include "muduo/base/Mutex.h"
#include "muduo/net/EventLoop.h"
#include "muduo/net/TcpServer.h"
#include "muduo/net/TcpClient.h"
#include "muduo/net/InetAddress.h"

#include <unordered_map>
#include <string>
#include <functional>

namespace muduo
{
namespace net
{

struct ServiceNode
{
  InetAddress address;
  bool isAlive;
  Timestamp lastHeartbeat;
};

class ServiceRegistry : noncopyable
{
 public:
  using NodeChangeCallback = std::function<void(const std::string& nodeId, bool isAlive)>;

  ServiceRegistry(EventLoop* loop, const InetAddress& listenAddr);
  ~ServiceRegistry();

  void start();
  void stop();

  // 注册服务节点
  void registerNode(const std::string& nodeId, const InetAddress& address);
  // 注销服务节点
  void unregisterNode(const std::string& nodeId);
  // 批量查询节点状态
  std::unordered_map<std::string, bool> batchQueryNodes(const std::vector<std::string>& nodeIds);
  // 设置节点状态变更回调
  void setNodeChangeCallback(NodeChangeCallback cb);

 private:
  // TcpServer回调
  void onConnection(const TcpConnectionPtr& conn);
  void onMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp receiveTime);

  // 心跳定时器回调
  void onHeartbeatTimer();
  // 发送心跳包
  void sendHeartbeat(const std::string& nodeId);
  // 处理心跳响应
  void handleHeartbeatResponse(const std::string& nodeId);
  // 节点状态变更
  void nodeStateChanged(const std::string& nodeId, bool isAlive);

  EventLoop* loop_;
  TcpServer server_;

  // 服务节点映射
  mutable MutexLock mutex_;
  std::unordered_map<std::string, ServiceNode> nodes_ GUARDED_BY(mutex_);
  // 节点ID到TcpConnection的映射
  std::unordered_map<std::string, TcpConnectionPtr> nodeConnections_ GUARDED_BY(mutex_);

  // 心跳定时器ID
  TimerId heartbeatTimerId_;
  // 心跳间隔（秒）
  const double heartbeatInterval_ = 5.0;
  // 节点超时时间（秒）
  const double nodeTimeout_ = 15.0;

  // 节点状态变更回调
  NodeChangeCallback nodeChangeCallback_;
};

}  // namespace net
}  // namespace muduo

#endif  // MUDUO_EXAMPLES_SERVICE_REGISTRY_SERVICEREGISTRY_H
