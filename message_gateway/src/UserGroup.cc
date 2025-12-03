// Copyright 2024, Message Gateway Team. All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include "UserGroup.h"
#include "muduo/net/Buffer.h"

namespace message_gateway {

UserGroup::UserGroup(MessageGatewayServer* server)
    : server_(server) {
}

UserGroup::~UserGroup() {
}

void UserGroup::addUserToGroup(const std::string& userId, const std::string& groupId, const muduo::net::TcpConnectionPtr& conn) {
  std::lock_guard<std::mutex> lock(mutex_);

  // 添加用户ID到连接的映射
  userIdToConn_[userId] = conn;

  // 添加用户到用户组
  groupIdToUserIds_[groupId].insert(userId);

  // 添加用户组到用户的映射
  userIdToGroupIds_[userId].insert(groupId);
}

void UserGroup::removeUserFromGroup(const std::string& userId, const std::string& groupId) {
  std::lock_guard<std::mutex> lock(mutex_);

  // 从用户组中移除用户
  auto groupIt = groupIdToUserIds_.find(groupId);
  if (groupIt != groupIdToUserIds_.end()) {
    groupIt->second.erase(userId);
    // 如果用户组为空，移除用户组
    if (groupIt->second.empty()) {
      groupIdToUserIds_.erase(groupIt);
    }
  }

  // 从用户的用户组列表中移除用户组
  auto userIt = userIdToGroupIds_.find(userId);
  if (userIt != userIdToGroupIds_.end()) {
    userIt->second.erase(groupId);
    // 如果用户没有加入任何用户组，移除用户
    if (userIt->second.empty()) {
      userIdToGroupIds_.erase(userIt);
      userIdToConn_.erase(userId);
    }
  }
}

void UserGroup::removeUserFromAllGroups(const std::string& userId) {
  std::lock_guard<std::mutex> lock(mutex_);

  // 从所有用户组中移除用户
  auto userIt = userIdToGroupIds_.find(userId);
  if (userIt != userIdToGroupIds_.end()) {
    for (const auto& groupId : userIt->second) {
      auto groupIt = groupIdToUserIds_.find(groupId);
      if (groupIt != groupIdToUserIds_.end()) {
        groupIt->second.erase(userId);
        // 如果用户组为空，移除用户组
        if (groupIt->second.empty()) {
          groupIdToUserIds_.erase(groupIt);
        }
      }
    }
  }

  // 移除用户的所有信息
  userIdToGroupIds_.erase(userId);
  userIdToConn_.erase(userId);
}

muduo::net::TcpConnectionPtr UserGroup::getUserConnection(const std::string& userId) {
  std::lock_guard<std::mutex> lock(mutex_);

  auto it = userIdToConn_.find(userId);
  if (it != userIdToConn_.end()) {
    return it->second;
  }

  return nullptr;
}

std::unordered_set<muduo::net::TcpConnectionPtr> UserGroup::getGroupConnections(const std::string& groupId) {
  std::lock_guard<std::mutex> lock(mutex_);

  std::unordered_set<muduo::net::TcpConnectionPtr> connections;

  auto groupIt = groupIdToUserIds_.find(groupId);
  if (groupIt != groupIdToUserIds_.end()) {
    for (const auto& userId : groupIt->second) {
      auto userIt = userIdToConn_.find(userId);
      if (userIt != userIdToConn_.end()) {
        connections.insert(userIt->second);
      }
    }
  }

  return connections;
}

bool UserGroup::sendMessageToUser(const std::string& userId, const std::string& message) {
  auto conn = getUserConnection(userId);
  if (conn) {
    conn->send(message);
    return true;
  }

  return false;
}

int UserGroup::sendMessageToGroup(const std::string& groupId, const std::string& message) {
  auto connections = getGroupConnections(groupId);
  int sentCount = 0;

  for (const auto& conn : connections) {
    conn->send(message);
    sentCount++;
  }

  return sentCount;
}

}  // namespace message_gateway