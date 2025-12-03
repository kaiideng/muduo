// Copyright (c) 2024 Vehicle Message Broker Project
// Use of this source code is governed by a BSD-style license

#include "SmartRouter.h"
#include "muduo/base/Logging.h"
#include <cmath>

using namespace muduo;
using namespace muduo::net;

SmartRouter::SmartRouter()
{
  LOG_INFO << "SmartRouter::SmartRouter";
}

SmartRouter::~SmartRouter()
{
  LOG_INFO << "SmartRouter::~SmartRouter";
}

void SmartRouter::addEdgeNode(const EdgeNode& node)
{
  MutexLockGuard lock(mutex_);
  edgeNodes_[node.nodeId] = node;
  
  LOG_INFO << "Added edge node: " << node.nodeId 
           << " IP: " << node.ipAddress 
           << " Port: " << node.port 
           << " Latitude: " << node.latitude 
           << " Longitude: " << node.longitude;
}

void SmartRouter::removeEdgeNode(int nodeId)
{
  MutexLockGuard lock(mutex_);
  auto it = edgeNodes_.find(nodeId);
  if (it != edgeNodes_.end())
  {
    LOG_INFO << "Removed edge node: " << nodeId;
    edgeNodes_.erase(it);
  }
  else
  {
    LOG_WARN << "Edge node not found: " << nodeId;
  }
}

void SmartRouter::updateEdgeNode(const EdgeNode& node)
{
  MutexLockGuard lock(mutex_);
  auto it = edgeNodes_.find(node.nodeId);
  if (it != edgeNodes_.end())
  {
    it->second = node;
    LOG_INFO << "Updated edge node: " << node.nodeId 
             << " Load: " << node.load;
  }
  else
  {
    LOG_WARN << "Edge node not found: " << node.nodeId;
  }
}

EdgeNode SmartRouter::findNearestNode(const VehiclePosition& position) const
{
  MutexLockGuard lock(mutex_);
  
  if (edgeNodes_.empty())
  {
    // 返回默认节点
    EdgeNode defaultNode;
    defaultNode.nodeId = -1;
    defaultNode.latitude = 0.0;
    defaultNode.longitude = 0.0;
    defaultNode.ipAddress = "127.0.0.1";
    defaultNode.port = 8888;
    defaultNode.load = 0;
    
    return defaultNode;
  }
  
  EdgeNode nearestNode = edgeNodes_.begin()->second;
  double minDistance = calculateDistance(position.latitude, position.longitude,
                                          nearestNode.latitude, nearestNode.longitude);
  
  for (auto it = edgeNodes_.begin(); it != edgeNodes_.end(); ++it)
  {
    const EdgeNode& node = it->second;
    double distance = calculateDistance(position.latitude, position.longitude,
                                        node.latitude, node.longitude);
    
    // 找到距离最近且负载较低的节点
    if (distance < minDistance || 
        (distance == minDistance && node.load < nearestNode.load))
    {
      minDistance = distance;
      nearestNode = node;
    }
  }
  
  LOG_DEBUG << "Nearest node for position (" << position.latitude 
            << ", " << position.longitude << ") is node " << nearestNode.nodeId 
            << " Distance: " << minDistance << " km";
  
  return nearestNode;
}

void SmartRouter::routeMessage(const string& terminalId, 
                                const string& message, 
                                MessagePriority priority)
{
  // 这里需要实现基于车辆位置的智能路由逻辑
  // 暂时假设已经获取到终端的位置信息
  VehiclePosition terminalPosition = {0.0, 0.0, 0};  // 实际应用中应该从终端状态中获取
  
  // 找到最近的边缘节点
  EdgeNode nearestNode = findNearestNode(terminalPosition);
  
  if (nearestNode.nodeId == -1)
  {
    // 没有找到边缘节点，直接发送到本地
    if (sendMessageCallback_)
    {
      sendMessageCallback_(terminalId, message, priority);
    }
  }
  else
  {
    // 这里需要实现将消息转发到边缘节点的逻辑
    // 暂时使用日志代替
    LOG_INFO << "Routing message to terminal: " << terminalId 
             << " via edge node: " << nearestNode.nodeId 
             << " IP: " << nearestNode.ipAddress 
             << " Port: " << nearestNode.port 
             << " Priority: " << priority;
    
    // 实际应用中应该将消息转发到边缘节点
    // 这里暂时直接发送到本地
    if (sendMessageCallback_)
    {
      sendMessageCallback_(terminalId, message, priority);
    }
  }
}

void SmartRouter::setSendMessageCallback(const std::function<void(const string&, const string&, MessagePriority)>& callback)
{
  sendMessageCallback_ = callback;
}

std::vector<EdgeNode> SmartRouter::getAllEdgeNodes() const
{
  MutexLockGuard lock(mutex_);
  
  std::vector<EdgeNode> nodes;
  for (auto it = edgeNodes_.begin(); it != edgeNodes_.end(); ++it)
  {
    nodes.push_back(it->second);
  }
  
  return nodes;
}

double SmartRouter::calculateDistance(double lat1, double lon1, double lat2, double lon2) const
{
  // 使用Haversine公式计算两个经纬度之间的距离
  const double R = 6371.0;  // 地球半径（单位：公里）
  
  double dLat = (lat2 - lat1) * M_PI / 180.0;
  double dLon = (lon2 - lon1) * M_PI / 180.0;
  
  double a = sin(dLat / 2) * sin(dLat / 2) + 
             cos(lat1 * M_PI / 180.0) * cos(lat2 * M_PI / 180.0) * 
             sin(dLon / 2) * sin(dLon / 2);
  
  double c = 2 * atan2(sqrt(a), sqrt(1 - a));
  double distance = R * c;  // 距离（单位：公里）
  
  return distance;
}
