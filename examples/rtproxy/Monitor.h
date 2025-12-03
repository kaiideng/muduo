#ifndef MUDUO_EXAMPLES_RTPROXY_MONITOR_H
#define MUDUO_EXAMPLES_RTPROXY_MONITOR_H

#include "muduo/base/noncopyable.h"
#include "muduo/base/Atomic.h"
#include "muduo/base/Mutex.h"
#include "muduo/base/Timestamp.h"
#include <string>
#include <map>
#include <vector>

namespace muduo {
namespace net {

struct BandwidthStats {
  AtomicInt64 bytesIn;
  AtomicInt64 bytesOut;
  AtomicInt64 packetsIn;
  AtomicInt64 packetsOut;
  Timestamp lastUpdate;
};

struct ConnectionStats {
  AtomicInt64 totalConnections;
  AtomicInt64 activeConnections;
  AtomicInt64 newConnections;
  AtomicInt64 closedConnections;
};

struct StreamStats {
  AtomicInt64 totalAudioPackets;
  AtomicInt64 totalVideoPackets;
  AtomicInt64 missingAudioPackets;
  AtomicInt64 missingVideoPackets;
  AtomicInt64 retransmittedAudioPackets;
  AtomicInt64 retransmittedVideoPackets;
  AtomicInt64 audioPacketDelay;
  AtomicInt64 videoPacketDelay;
};

struct MessageStats {
  AtomicInt64 totalTextMessages;
  AtomicInt64 cachedTextMessages;
  AtomicInt64 deliveredTextMessages;
  AtomicInt64 retransmittedTextMessages;
  AtomicInt64 textMessageDelay;
};

struct SystemStats {
  AtomicInt64 cpuUsage;
  AtomicInt64 memoryUsage;
  AtomicInt64 diskUsage;
  Timestamp lastUpdate;
};

class Monitor : noncopyable {
public:
  Monitor();
  ~Monitor();

  // 单例模式
  static Monitor& instance();
  
  // 启动监控
  void start(EventLoop* loop, int intervalSeconds = 1);
  
  // 停止监控
  void stop();
  
  // 更新带宽统计
  void updateBandwidth(int64_t bytesIn, int64_t bytesOut, int64_t packetsIn, int64_t packetsOut);
  
  // 更新连接统计
  void updateConnectionStats(bool isNewConnection);
  
  // 更新流统计
  void updateStreamStats(MessageType type, bool isMissing, bool isRetransmitted, int64_t delay = 0);
  
  // 更新消息统计
  void updateMessageStats(bool isCached, bool isDelivered, bool isRetransmitted, int64_t delay = 0);
  
  // 获取带宽统计
  BandwidthStats getBandwidthStats();
  
  // 获取连接统计
  ConnectionStats getConnectionStats();
  
  // 获取流统计
  StreamStats getStreamStats();
  
  // 获取消息统计
  MessageStats getMessageStats();
  
  // 获取系统统计
  SystemStats getSystemStats();
  
  // 生成监控报告（JSON格式）
  std::string generateReport();
  
private:
  void updateSystemStats();
  void reportStats();
  
  bool running_;
  int intervalSeconds_;
  EventLoop* loop_;
  TimerId timerId_;
  
  BandwidthStats bandwidthStats_;
  ConnectionStats connectionStats_;
  StreamStats streamStats_;
  MessageStats messageStats_;
  SystemStats systemStats_;
  
  // 历史统计数据（用于计算平均值）
  MutexLock historyMutex_;
  std::deque<BandwidthStats> bandwidthHistory_ GUARDED_BY(historyMutex_);
  std::deque<StreamStats> streamHistory_ GUARDED_BY(historyMutex_);
  std::deque<MessageStats> messageHistory_ GUARDED_BY(historyMutex_);
  
  static const size_t kHistorySize = 60; // 保存60秒的历史数据
};

} // namespace net
} // namespace muduo

#endif // MUDUO_EXAMPLES_RTPROXY_MONITOR_H
