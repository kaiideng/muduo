// Copyright 2024, Message Gateway Team. All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#ifndef USER_GROUP_H
#define USER_GROUP_H

#include "MessageGatewayServer.h"
#include <unordered_map>
#include <unordered_set>
#include <string>
#include <mutex>

namespace message_gateway {

///
/// 用户组管理类
/// 实现用户分组管理和用户连接的添加、移除、查询等功能
///
class UserGroup : noncopyable {
public:
  explicit UserGroup(MessageGatewayServer* server);
  ~UserGroup();

  /// 添加用户连接到指定用户组
  /// @param userId 用户ID
  /// @param groupId 用户组ID
  /// @param conn 用户连接
  void addUserToGroup(const std::string& userId, const std::string& groupId, const muduo::net::TcpConnectionPtr& conn);

  /// 从指定用户组移除用户连接
  /// @param userId 用户ID
  /// @param groupId 用户组ID
  void removeUserFromGroup(const std::string& userId, const std::string& groupId);

  /// 从所有用户组移除用户连接
  /// @param userId 用户ID
  void removeUserFromAllGroups(const std::string& userId);

  /// 根据用户ID获取用户连接
  /// @param userId 用户ID
  /// @return 用户连接，如果不存在则返回nullptr
  muduo::net::TcpConnectionPtr getUserConnection(const std::string& userId);

  /// 获取指定用户组的所有用户连接
  /// @param groupId 用户组ID
  /// @return 用户连接集合，如果用户组不存在则返回空集合
  std::unordered_set<muduo::net::TcpConnectionPtr> getGroupConnections(const std::string& groupId);

  /// 向指定用户发送消息
  /// @param userId 用户ID
  /// @param message 消息内容
  /// @return 发送成功返回true，否则返回false
  bool sendMessageToUser(const std::string& userId, const std::string& message);

  /// 向指定用户组发送消息
  /// @param groupId 用户组ID
  /// @param message 消息内容
  /// @return 发送成功的用户数
  int sendMessageToGroup(const std::string& groupId, const std::string& message);

private:
  MessageGatewayServer* server_;  ///< 所属的服务器实例

  std::mutex mutex_;  ///< 保护数据结构的互斥锁

  /// 用户ID到用户连接的映射
  std::unordered_map<std::string, muduo::net::TcpConnectionPtr> userIdToConn_;

  /// 用户组ID到用户ID集合的映射
  std::unordered_map<std::string, std::unordered_set<std::string>> groupIdToUserIds_;

  /// 用户ID到用户组ID集合的映射
  std::unordered_map<std::string, std::unordered_set<std::string>> userIdToGroupIds_;
};

}  // namespace message_gateway

#endif  // USER_GROUP_H