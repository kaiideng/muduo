// Copyright (c) 2024 Vehicle Message Broker Project
// Use of this source code is governed by a BSD-style license

#ifndef SMART_ROUTER_H
#define SMART_ROUTER_H

#include "VehicleMessageBroker.h"
#include "muduo/base/Mutex.h"
#include <map>
#include <vector>
#include <string>

namespace muduo
{
namespace net
{

// 边缘节点信息
struct EdgeNode
{
  int nodeId;                   // 节点ID
  double latitude;              // 纬度
  double longitude;             // 经度
  std::string ipAddress;        // IP地址
  int port;                      // 端口
  int load;                      // 负载（0-100）
};

class SmartRouter : noncopyable
{
public:
  SmartRouter();
  ~SmartRouter();
  
  // 添加边缘节点
  void addEdgeNode(const EdgeNode& node);
  
  // 移除边缘节点
  void removeEdgeNode(int nodeId);
  
  // 更新边缘节点信息
  void updateEdgeNode(const EdgeNode& node);
  
  // 找到最近的边缘节点
  EdgeNode findNearestNode(const VehiclePosition& position) const;
  
  // 路由消息到目标终端
  void routeMessage(const string& terminalId, 
                    const string& message, 
                    MessagePriority priority = kNormal);
  
  // 设置消息发送回调
  void setSendMessageCallback(const std::function<void(const string&, const string&, MessagePriority)>& callback);
  
  // 获取所有边缘节点信息
  std::vector<EdgeNode> getAllEdgeNodes() const;
  
private:
  // 计算两个位置之间的距离（单位：公里）
  double calculateDistance(double lat1, double lon1, double lat2, double lon2) const;
  
  mutable MutexLock mutex_;
  std::map<int, EdgeNode> edgeNodes_;  // 边缘节点映射（节点ID -> 节点信息）
  
  // 消息发送回调
  std::function<void(const string&, const string&, MessagePriority)> sendMessageCallback_;
};

}  // namespace net
}  // namespace muduo

#endif  // SMART_ROUTER_H
