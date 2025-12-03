// Copyright 2024, Message Gateway Team. All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#ifndef MESSAGE_ROUTER_H
#define MESSAGE_ROUTER_H

#include "MessageGatewayServer.h"
#include <unordered_map>
#include <string>
#include <mutex>
#include <vector>

namespace message_gateway {

/// 集群节点信息
struct ClusterNode {
  std::string nodeId;  ///< 节点ID
  std::string ip;  ///< 节点IP地址
  uint16_t port;  ///< 节点端口
  bool isAlive;  ///< 节点是否存活
  muduo::Timestamp lastHeartbeatTime;  ///< 最后心跳时间
};

/// 路由表条目
struct RoutingTableEntry {
  std::string userId;  ///< 用户ID
  std::string nodeId;  ///< 用户所在的节点ID
  muduo::Timestamp lastUpdateTime;  ///< 最后更新时间
};

///
/// 消息路由器
/// 实现跨集群路由转发功能
///
class MessageRouter : noncopyable {
public:
  explicit MessageRouter(MessageGatewayServer* server);
  ~MessageRouter();

  /// 添加集群节点
  /// @param nodeId 节点ID
  /// @param ip 节点IP地址
  /// @param port 节点端口
  void addClusterNode(const std::string& nodeId, const std::string& ip, uint16_t port);

  /// 移除集群节点
  /// @param nodeId 节点ID
  void removeClusterNode(const std::string& nodeId);

  /// 更新节点心跳
  /// @param nodeId 节点ID
  void updateNodeHeartbeat(const std::string& nodeId);

  /// 路由消息到指定用户
  /// @param userId 用户ID
  /// @param message 消息内容
  /// @return 路由成功返回true，否则返回false
  bool routeMessageToUser(const std::string& userId, const std::string& message);

  /// 路由消息到指定用户组
  /// @param groupId 用户组ID
  /// @param message 消息内容
  /// @return 路由成功的用户数
  int routeMessageToGroup(const std::string& groupId, const std::string& message);

  /// 更新用户路由信息
  /// @param userId 用户ID
  /// @param nodeId 节点ID
  void updateUserRoute(const std::string& userId, const std::string& nodeId);

  /// 清理超时的路由信息
  /// @param timeout 超时时间（秒）
  void cleanTimeoutRoutes(int timeout = 300);

  /// 清理死亡的节点
  /// @param timeout 超时时间（秒）
  void cleanDeadNodes(int timeout = 60);

private:
  MessageGatewayServer* server_;  ///< 所属的服务器实例

  std::mutex mutex_;  ///< 保护数据结构的互斥锁

  /// 节点ID到节点信息的映射
  std::unordered_map<std::string, ClusterNode> nodeIdToNode_;

  /// 用户ID到路由表条目的映射
  std::unordered_map<std::string, RoutingTableEntry> userIdToRoute_;

  /// 获取用户所在的节点
  /// @param userId 用户ID
  /// @return 节点信息，如果用户不存在则返回空
  ClusterNode getNodeForUser(const std::string& userId);

  /// 发送消息到指定节点
  /// @param nodeId 节点ID
  /// @param message 消息内容
  /// @return 发送成功返回true，否则返回false
  bool sendMessageToNode(const std::string& nodeId, const std::string& message);
};

}  // namespace message_gateway

#endif  // MESSAGE_ROUTER_H