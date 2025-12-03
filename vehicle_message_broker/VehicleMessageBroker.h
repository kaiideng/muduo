// Copyright (c) 2024 Vehicle Message Broker Project
// Use of this source code is governed by a BSD-style license

#ifndef VEHICLE_MESSAGE_BROKER_H
#define VEHICLE_MESSAGE_BROKER_H

#include "muduo/net/TcpServer.h"
#include "muduo/base/Atomic.h"
#include "MessagePriorityScheduler.h"
#include "SmartRouter.h"
#include "MessageCompressor.h"
#include "MessageResender.h"
#include <map>
#include <string>

namespace muduo
{
namespace net
{

// 消息优先级枚举
enum MessagePriority
{
  kEmergency = 0,  // 紧急消息（≤50ms延迟）
  kHigh = 1,       // 高优先级消息
  kNormal = 2,     // 普通消息（≤200ms延迟）
  kLow = 3          // 低优先级消息
};

// 车辆位置信息
struct VehiclePosition
{
  double latitude;  // 纬度
  double longitude; // 经度
  int nodeId;       // 最近的边缘节点ID
};

// 终端状态
struct TerminalStatus
{
  bool online;              // 在线状态
  VehiclePosition position; // 位置信息
  int lastHeartbeat;       // 最后心跳时间（秒）
};

class VehicleMessageBroker : noncopyable
{
public:
  VehicleMessageBroker(EventLoop* loop,
                       const InetAddress& listenAddr,
                       const string& nameArg);
  
  ~VehicleMessageBroker();
  
  // 启动服务器
  void start();
  
  // 设置线程数
  void setThreadNum(int numThreads);
  
  // 终端上线
  void terminalOnline(const string& terminalId, const VehiclePosition& position);
  
  // 终端下线
  void terminalOffline(const string& terminalId);
  
  // 更新终端位置
  void updateTerminalPosition(const string& terminalId, const VehiclePosition& position);
  
  // 发送消息（支持优先级）
  void sendMessage(const string& terminalId, 
                   const string& message, 
                   MessagePriority priority = kNormal);
  
  // 获取终端状态
  TerminalStatus getTerminalStatus(const string& terminalId) const;
  
  // 获取在线终端数量
  int getOnlineTerminalCount() const;
  
  // 获取每个优先级队列的大小
  std::vector<int> getQueueSizes() const;
  
  // 添加边缘节点
  void addEdgeNode(const EdgeNode& node);
  
  // 移除边缘节点
  void removeEdgeNode(int nodeId);
  
  // 更新边缘节点信息
  void updateEdgeNode(const EdgeNode& node);
  
  // 获取所有边缘节点信息
  std::vector<EdgeNode> getAllEdgeNodes() const;
  
  // 压缩消息
  bool compressMessage(const std::string& input, std::string& output) const;
  
  // 解压缩消息
  bool decompressMessage(const std::string& input, std::string& output) const;
  
  // 获取指定终端的待发送消息数量
  int getPendingMessageCount(const std::string& terminalId) const;
  
  // 获取所有终端的待发送消息总数
  int getTotalPendingMessageCount() const;
  
  // 启动Web API服务器
  void startWebApiServer(int port);
  
private:
  // 内部消息发送函数
  void sendMessageInternal(const string& terminalId, const string& message);
  
  // 新连接回调
  void onConnection(const TcpConnectionPtr& conn);
  
  // 消息回调
  void onMessage(const TcpConnectionPtr& conn, 
                 Buffer* buf, 
                 Timestamp receiveTime);
  
  // 写完成回调
  void onWriteComplete(const TcpConnectionPtr& conn);
  
  // 关闭回调
  void onClose(const TcpConnectionPtr& conn);
  
  // 连接管理
  void removeConnection(const TcpConnectionPtr& conn);
  
  TcpServer server_;
  std::unique_ptr<MessagePriorityScheduler> scheduler_;  // 消息优先级调度器
  std::unique_ptr<SmartRouter> smartRouter_;              // 智能路由模块
  std::unique_ptr<MessageCompressor> messageCompressor_;  // 消息压缩模块
  std::unique_ptr<MessageResender> messageResender_;      // 消息补发模块
  std::unique_ptr<WebApiServer> webApiServer_;              // Web API服务器
  
  // 终端ID到连接的映射
  std::map<string, TcpConnectionPtr> terminalConnections_;
  
  // 终端ID到状态的映射
  std::map<string, TerminalStatus> terminalStatus_;
  
  // 在线终端数量
  AtomicInt32 onlineCount_;
};

}  // namespace net
}  // namespace muduo

#endif  // VEHICLE_MESSAGE_BROKER_H
