// Copyright 2024, Your Name. All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#ifndef MEDIA_PROXY_H
#define MEDIA_PROXY_H

#include "muduo/net/TcpServer.h"
#include "muduo/net/TcpClient.h"
#include "muduo/net/EventLoop.h"
#include "muduo/base/Atomic.h"
#include "muduo/base/Mutex.h"
#include "muduo/base/Types.h"
#include <map>
#include <unordered_map>
#include <queue>
#include <memory>
#include <vector>
#include <string>

using namespace muduo;
using namespace muduo::net;

// 消息类型枚举
enum class MessageType : uint8_t {
  TEXT = 0x01,
  AUDIO = 0x02,
  VIDEO = 0x03,
  ACK = 0x04,
  RETRANSMIT = 0x05
};

// 消息头结构
struct MessageHeader {
  uint32_t messageId;      // 消息ID（4字节）
  MessageType type;        // 消息类型（1字节）
  uint32_t totalLength;    // 总长度（4字节）
  uint16_t fragmentIndex;  // 分片索引（2字节）
  uint16_t totalFragments; // 总分片数（2字节）
  uint64_t timestamp;      // 时间戳（8字节）
};

// 分片信息结构
struct ChunkInfo {
  std::string data;               // 分片数据
  Timestamp sendTime;             // 发送时间
  int retryCount;                 // 重传次数
  bool acknowledged;              // 是否已确认
  
  ChunkInfo(std::string d);
};

// 连接上下文
  struct ConnectionContext {
    TcpConnectionPtr clientConn;    // 客户端连接
    TcpConnectionPtr upstreamConn;  // 上游服务器连接
    std::string clientId;           // 客户端ID
    std::string upstreamId;         // 上游服务器ID
    
    // 分片传输相关
    int64_t nextChunkId;            // 下一个分片ID
    std::unordered_map<int64_t, ChunkInfo> pendingChunks; // 待确认的分片
    TimerId retransmissionTimer;    // 重传定时器
    
    // 消息缓存（断连补发用）
    std::queue<std::string> messageCache; // 消息缓存
    size_t maxCacheSize;            // 最大缓存大小
    bool isClientConnected;         // 客户端是否连接
    bool isUpstreamConnected;       // 上游是否连接
    
    // 差异化调度相关
    std::queue<std::string> textQueue; // 文本消息队列
    std::queue<std::string> mediaQueue; // 音视频流队列
    bool isSending;                 // 是否正在发送数据
    TimerId scheduleTimer;          // 调度定时器
    
    ConnectionContext();
  };

// 代理配置
struct ProxyConfig {
  uint16_t listenPort;
  std::string upstreamHost;
  uint16_t upstreamPort;
  size_t fragmentSize;       // 分片大小（默认1400字节）
  int retransmitTimeoutMs;   // 重传超时（默认100ms）
  int maxRetransmitAttempts; // 最大重传次数（默认3次）
  int threadPoolSize;        // 线程池大小
  
  ProxyConfig() 
    : listenPort(8888), 
      upstreamPort(9999),
      fragmentSize(1400),
      retransmitTimeoutMs(100),
      maxRetransmitAttempts(3),
      threadPoolSize(4) {}
};

class MediaProxy : noncopyable {
public:
  MediaProxy(EventLoop* loop, const ProxyConfig& config);
  ~MediaProxy();
  
  void start();
  void stop();
  
  // 性能统计
  struct Stats {
    AtomicInt64 totalConnections;
    AtomicInt64 activeConnections;
    AtomicInt64 totalBytesSent;
    AtomicInt64 totalBytesReceived;
    AtomicInt64 totalMessages;
    AtomicInt64 totalRetransmissions;
    AtomicInt64 totalDroppedPackets;
  };
  
  const Stats& getStats() const { return stats_; }
  
private:
  void onClientConnection(const TcpConnectionPtr& conn);
  void onUpstreamConnection(const TcpConnectionPtr& conn);
  void onClientMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp time);
  void onUpstreamMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp time);
  void handleTextMessage(const std::shared_ptr<ConnectionContext>& ctx, const std::string& msg, Timestamp time);
  void handleMediaStream(const std::shared_ptr<ConnectionContext>& ctx, const std::string& msg, Timestamp time);
  void connectToUpstream(const std::shared_ptr<ConnectionContext>& ctx);
  void cacheMessage(const std::shared_ptr<ConnectionContext>& ctx, const std::string& msg);
  void handleAckMessage(const std::shared_ptr<ConnectionContext>& ctx, int64_t chunkId);
  void checkRetransmissions(const std::shared_ptr<ConnectionContext>& ctx);
  void scheduleMessages(const std::shared_ptr<ConnectionContext>& ctx);
  
  EventLoop* loop_;
  ProxyConfig config_;
  
  TcpServer clientServer_;
  
  // 连接上下文映射
  MutexLock mutex_;
  std::unordered_map<string, std::shared_ptr<ConnectionContext>> contexts_ GUARDED_BY(mutex_);
  
  Stats stats_;
};

#endif // MEDIA_PROXY_H
