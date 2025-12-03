// Copyright 2024, Trae AI.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

// Author: Trae AI (traeai@traeai.com)

#ifndef REALTIME_PROXY_REALTIME_PROXY_H
#define REALTIME_PROXY_REALTIME_PROXY_H

#include "muduo/base/Atomic.h"
#include "muduo/base/Types.h"
#include "muduo/net/TcpServer.h"
#include "muduo/net/TcpConnection.h"
#include "MessageProtocol.h"
#include <map>
#include <queue>
#include <memory>
#include <mutex>
#include <condition_variable>

namespace muduo {
namespace net {

// 客户端连接信息
struct ClientInfo {
  TcpConnectionPtr conn;
  uint32_t client_id;
  Timestamp last_active_time;
  std::queue<TextMessage> text_cache; // 断连时的文本消息缓存
};

// 流数据重传缓存
struct StreamRetryCache {
  StreamData data;
  Timestamp send_time;
  int retry_count;
};

class RealtimeProxy : noncopyable {
public:
  RealtimeProxy(EventLoop* loop, const InetAddress& listenAddr, const string& nameArg);
  ~RealtimeProxy();

  // 启动代理服务器
  void start();

  // 设置线程数
  void setThreadNum(int numThreads);

private:
  // 连接回调
  void onConnection(const TcpConnectionPtr& conn);
  
  // 消息回调
  void onMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp receiveTime);
  
  // 处理文本消息
  void handleTextMessage(const TcpConnectionPtr& conn, const TextMessage& msg);
  
  // 处理流数据
  void handleStreamData(const TcpConnectionPtr& conn, const StreamData& data);
  
  // 处理流确认
  void handleStreamAck(const TcpConnectionPtr& conn, const StreamAck& ack);
  
  // 处理重连请求
  void handleReconnectRequest(const TcpConnectionPtr& conn, const MessageHeader& header);
  
  // 路由消息到目标客户端
  bool routeMessage(uint32_t to_id, const MessageHeader& header, const void* data, size_t length);
  
  // 路由文本消息
  bool routeTextMessage(uint32_t to_id, const TextMessage& msg);
  
  // 路由流数据
  bool routeStreamData(uint32_t to_id, const StreamData& data);
  
  // 路由流确认
  bool routeStreamAck(uint32_t to_id, const StreamAck& ack);
  
  // 检查流数据是否需要重传
  void checkStreamRetry();
  
  // 添加到流重传缓存
  void addToStreamRetryCache(const StreamData& data);
  
  // 移除流重传缓存中的数据
  void removeFromStreamRetryCache(uint32_t stream_id, uint32_t sequence);
  
  // 补发缓存的文本消息
  void补发TextCache(uint32_t client_id);

  TcpServer server_;
  EventLoop* loop_;
  
  // 客户端连接映射（client_id -> ClientInfo）
  std::map<uint32_t, std::shared_ptr<ClientInfo>> clients_;
  mutable std::mutex clients_mutex_;
  
  // 连接ID映射（connection name -> client_id）
  std::map<std::string, uint32_t> conn_to_client_;
  mutable std::mutex conn_to_client_mutex_;
  
  // 流重传缓存（stream_id -> sequence -> StreamRetryCache）
  std::map<uint32_t, std::map<uint32_t, StreamRetryCache>> stream_retry_cache_;
  mutable std::mutex stream_retry_mutex_;
  
  // 消息ID生成器
  AtomicInt32 next_message_id_;
  
  // 重传检查定时器ID
  TimerId retry_check_timer_;
};

} // namespace net
} // namespace muduo

#endif // REALTIME_PROXY_REALTIME_PROXY_H
