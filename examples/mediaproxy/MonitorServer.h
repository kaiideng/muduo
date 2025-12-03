// Copyright 2024, Your Name. All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#ifndef MONITOR_SERVER_H
#define MONITOR_SERVER_H

#include "muduo/net/TcpServer.h"
#include "muduo/net/EventLoop.h"
#include "muduo/base/Atomic.h"
#include "muduo/base/Mutex.h"
#include <string>
#include <unordered_map>
#include <memory>

using namespace muduo;
using namespace muduo::net;

class MediaProxy;

class MonitorServer : noncopyable {
public:
  MonitorServer(EventLoop* loop, uint16_t port, MediaProxy* proxy);
  ~MonitorServer();
  
  void start();
  void stop();
  
  // 实时统计数据
  struct RealtimeStats {
    int64_t activeConnections;
    int64_t totalConnections;
    int64_t bytesSentPerSecond;
    int64_t bytesReceivedPerSecond;
    int64_t messagesPerSecond;
    int64_t retransmitRate;
    int64_t dropRate;
    int64_t avgLatencyMs;
    int64_t maxLatencyMs;
  };
  
  void updateStats();
  
private:
  void onConnection(const TcpConnectionPtr& conn);
  void onMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp time);
  void onWriteComplete(const TcpConnectionPtr& conn);
  
  // HTTP请求处理
  void handleHttpRequest(const TcpConnectionPtr& conn, const std::string& request);
  
  // 发送HTTP响应
  void sendHttpResponse(const TcpConnectionPtr& conn, int statusCode, 
                       const std::string& contentType, const std::string& content);
  
  // 处理WebSocket握手
  void handleWebSocketHandshake(const TcpConnectionPtr& conn, const std::string& request);
  
  // 处理WebSocket升级
  bool handleWebSocketUpgrade(const TcpConnectionPtr& conn, const std::string& request);
  void handleWebSocketFrame(const TcpConnectionPtr& conn, const std::string& frame);
  void sendWebSocketFrame(const TcpConnectionPtr& conn, const std::string& payload, 
                         uint8_t opcode = 0x1); // 0x1 = text frame
  
  // 生成监控页面
  std::string generateMonitorPage();
  
  // 生成实时统计数据的JSON
  std::string generateStatsJson();
  
  EventLoop* loop_;
  TcpServer server_;
  MediaProxy* proxy_;
  
  // 统计数据
  MutexLock mutex_;
  RealtimeStats currentStats_ GUARDED_BY(mutex_);
  
  // 历史统计数据（用于计算速率）
  int64_t lastBytesSent_;
  int64_t lastBytesReceived_;
  int64_t lastMessages_;
  int64_t lastRetransmissions_;
  Timestamp lastUpdateTime_;
  
  // WebSocket连接
  MutexLock wsMutex_;
  std::unordered_map<std::string, TcpConnectionPtr> wsConnections_ GUARDED_BY(wsMutex_);
};

#endif // MONITOR_SERVER_H
