// Copyright 2024, Message Gateway Team. All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include "MessageRouter.h"
#include "UserGroup.h"
#include "muduo/net/TcpClient.h"
#include "muduo/base/Timestamp.h"
#include <unordered_map>
#include <string>

namespace message_gateway {

MessageRouter::MessageRouter(MessageGatewayServer* server)
    : server_(server) {
}

MessageRouter::~MessageRouter() {
}

void MessageRouter::addClusterNode(const std::string& nodeId, const std::string& ip, uint16_t port) {
  std::lock_guard<std::mutex> lock(mutex_);

  ClusterNode node;
  node.nodeId = nodeId;
  node.ip = ip;
  node.port = port;
  node.isAlive = true;
  node.lastHeartbeatTime = muduo::Timestamp::now();

  nodeIdToNode_[nodeId] = node;
}

void MessageRouter::removeClusterNode(const std::string& nodeId) {
  std::lock_guard<std::mutex> lock(mutex_);

  nodeIdToNode_.erase(nodeId);

  // 移除所有指向该节点的路由条目
  std::vector<std::string> userIdsToErase;
  for (const auto& entry : userIdToRoute_) {
    if (entry.second.nodeId == nodeId) {
      userIdsToErase.push_back(entry.first);
    }
  }

  for (const std::string& userId : userIdsToErase) {
    userIdToRoute_.erase(userId);
  }
}

void MessageRouter::updateNodeHeartbeat(const std::string& nodeId) {
  std::lock_guard<std::mutex> lock(mutex_);

  auto it = nodeIdToNode_.find(nodeId);
  if (it != nodeIdToNode_.end()) {
    it->second.isAlive = true;
    it->second.lastHeartbeatTime = muduo::Timestamp::now();
  }
}

bool MessageRouter::routeMessageToUser(const std::string& userId, const std::string& message) {
  // 首先检查本地是否有该用户
  if (server_->getUserGroup()->sendMessageToUser(userId, message)) {
    return true;
  }

  // 本地没有该用户，路由到其他节点
  ClusterNode node = getNodeForUser(userId);
  if (node.isAlive) {
    // 构造跨节点消息
    std::string crossNodeMessage = "ROUTE_TO_USER:" + userId + ":" + message;
    return sendMessageToNode(node.nodeId, crossNodeMessage);
  }

  return false;
}

int MessageRouter::routeMessageToGroup(const std::string& groupId, const std::string& message) {
  int sentCount = 0;

  // 首先发送到本地用户组
  sentCount += server_->getUserGroup()->sendMessageToGroup(groupId, message);

  // 然后发送到其他节点
  std::lock_guard<std::mutex> lock(mutex_);

  for (const auto& nodeEntry : nodeIdToNode_) {
    if (nodeEntry.second.isAlive) {
      // 构造跨节点消息
      std::string crossNodeMessage = "ROUTE_TO_GROUP:" + groupId + ":" + message;
      if (sendMessageToNode(nodeEntry.first, crossNodeMessage)) {
        // 这里无法精确知道远程节点发送成功的用户数，暂时返回1表示发送到了该节点
        sentCount += 1;
      }
    }
  }

  return sentCount;
}

void MessageRouter::updateUserRoute(const std::string& userId, const std::string& nodeId) {
  std::lock_guard<std::mutex> lock(mutex_);

  RoutingTableEntry entry;
  entry.userId = userId;
  entry.nodeId = nodeId;
  entry.lastUpdateTime = muduo::Timestamp::now();

  userIdToRoute_[userId] = entry;
}

void MessageRouter::cleanTimeoutRoutes(int timeout) {
  std::lock_guard<std::mutex> lock(mutex_);

  muduo::Timestamp now = muduo::Timestamp::now();
  std::vector<std::string> userIdsToErase;

  for (const auto& entry : userIdToRoute_) {
    double elapsed = muduo::timeDifference(now, entry.second.lastUpdateTime);
    if (elapsed > timeout) {
      userIdsToErase.push_back(entry.first);
    }
  }

  for (const std::string& userId : userIdsToErase) {
    userIdToRoute_.erase(userId);
  }
}

void MessageRouter::cleanDeadNodes(int timeout) {
  std::lock_guard<std::mutex> lock(mutex_);

  muduo::Timestamp now = muduo::Timestamp::now();
  std::vector<std::string> nodeIdsToErase;

  for (const auto& entry : nodeIdToNode_) {
    double elapsed = muduo::timeDifference(now, entry.second.lastHeartbeatTime);
    if (elapsed > timeout) {
      entry.second.isAlive = false;
      nodeIdsToErase.push_back(entry.first);
    }
  }

  for (const std::string& nodeId : nodeIdsToErase) {
    removeClusterNode(nodeId);
  }
}

ClusterNode MessageRouter::getNodeForUser(const std::string& userId) {
  std::lock_guard<std::mutex> lock(mutex_);

  auto routeIt = userIdToRoute_.find(userId);
  if (routeIt != userIdToRoute_.end()) {
    auto nodeIt = nodeIdToNode_.find(routeIt->second.nodeId);
    if (nodeIt != nodeIdToNode_.end()) {
      return nodeIt->second;
    }
  }

  // 返回一个默认的空节点
  ClusterNode emptyNode;
  emptyNode.nodeId = "";
  emptyNode.ip = "";
  emptyNode.port = 0;
  emptyNode.isAlive = false;

  return emptyNode;
}

bool MessageRouter::sendMessageToNode(const std::string& nodeId, const std::string& message) {
  // 这里需要实现与其他节点的通信逻辑
  // 暂时使用一个简单的实现，实际项目中应该使用TcpClient或其他通信方式

  // 检查节点是否存在且存活
  std::lock_guard<std::mutex> lock(mutex_);

  auto it = nodeIdToNode_.find(nodeId);
  if (it == nodeIdToNode_.end() || !it->second.isAlive) {
    return false;
  }

  // 这里应该发送消息到目标节点
  // 暂时模拟发送成功
  return true;
}

}  // namespace message_gateway