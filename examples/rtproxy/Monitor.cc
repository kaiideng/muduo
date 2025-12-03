#include "examples/rtproxy/Monitor.h"
#include "muduo/base/Logging.h"
#include "muduo/base/Timestamp.h"
#include "muduo/net/EventLoop.h"
#include "muduo/net/TimerId.h"
#include <sstream>
#include <json/json.h> // 需要安装jsoncpp库

using namespace muduo;
using namespace muduo::net;

Monitor::Monitor()
  : running_(false),
    intervalSeconds_(1),
    loop_(nullptr) {
  bandwidthStats_.lastUpdate = Timestamp::now();
  systemStats_.lastUpdate = Timestamp::now();
}

Monitor::~Monitor() {
  stop();
}

Monitor& Monitor::instance() {
  static Monitor instance;
  return instance;
}

void Monitor::start(EventLoop* loop, int intervalSeconds) {
  if (running_) {
    return;
  }
  
  running_ = true;
  loop_ = loop;
  intervalSeconds_ = intervalSeconds;
  
  // 启动定时任务，定期更新系统统计和生成报告
  timerId_ = loop_->runEvery(intervalSeconds_, std::bind(&Monitor::reportStats, this));
  
  LOG_INFO << "Monitor started with interval " << intervalSeconds_ << " seconds";
}

void Monitor::stop() {
  if (!running_) {
    return;
  }
  
  running_ = false;
  if (loop_) {
    loop_->cancel(timerId_);
  }
  
  LOG_INFO << "Monitor stopped";
}

void Monitor::updateBandwidth(int64_t bytesIn, int64_t bytesOut, int64_t packetsIn, int64_t packetsOut) {
  bandwidthStats_.bytesIn.add(bytesIn);
  bandwidthStats_.bytesOut.add(bytesOut);
  bandwidthStats_.packetsIn.add(packetsIn);
  bandwidthStats_.packetsOut.add(packetsOut);
}

void Monitor::updateConnectionStats(bool isNewConnection) {
  if (isNewConnection) {
    connectionStats_.totalConnections.increment();
    connectionStats_.activeConnections.increment();
    connectionStats_.newConnections.increment();
  } else {
    connectionStats_.activeConnections.decrement();
    connectionStats_.closedConnections.increment();
  }
}

void Monitor::updateStreamStats(MessageType type, bool isMissing, bool isRetransmitted, int64_t delay) {
  if (type == MessageType::kAudio) {
    streamStats_.totalAudioPackets.increment();
    if (isMissing) {
      streamStats_.missingAudioPackets.increment();
    }
    if (isRetransmitted) {
      streamStats_.retransmittedAudioPackets.increment();
    }
    if (delay > 0) {
      streamStats_.audioPacketDelay.add(delay);
    }
  } else if (type == MessageType::kVideo) {
    streamStats_.totalVideoPackets.increment();
    if (isMissing) {
      streamStats_.missingVideoPackets.increment();
    }
    if (isRetransmitted) {
      streamStats_.retransmittedVideoPackets.increment();
    }
    if (delay > 0) {
      streamStats_.videoPacketDelay.add(delay);
    }
  }
}

void Monitor::updateMessageStats(bool isCached, bool isDelivered, bool isRetransmitted, int64_t delay) {
  messageStats_.totalTextMessages.increment();
  if (isCached) {
    messageStats_.cachedTextMessages.increment();
  }
  if (isDelivered) {
    messageStats_.deliveredTextMessages.increment();
  }
  if (isRetransmitted) {
    messageStats_.retransmittedTextMessages.increment();
  }
  if (delay > 0) {
    messageStats_.textMessageDelay.add(delay);
  }
}

BandwidthStats Monitor::getBandwidthStats() {
  return bandwidthStats_;
}

ConnectionStats Monitor::getConnectionStats() {
  return connectionStats_;
}

StreamStats Monitor::getStreamStats() {
  return streamStats_;
}

MessageStats Monitor::getMessageStats() {
  return messageStats_;
}

SystemStats Monitor::getSystemStats() {
  return systemStats_;
}

void Monitor::updateSystemStats() {
  // TODO: 实现系统统计信息的获取
  // 这里可以使用操作系统提供的API来获取CPU、内存、磁盘等信息
  // 例如，在Linux上可以读取/proc文件系统
  // 在Windows上可以使用Performance Counter API
  
  // 暂时使用模拟数据
  systemStats_.cpuUsage = rand() % 100;
  systemStats_.memoryUsage = rand() % 100;
  systemStats_.diskUsage = rand() % 100;
  systemStats_.lastUpdate = Timestamp::now();
}

void Monitor::reportStats() {
  // 更新系统统计信息
  updateSystemStats();
  
  // 保存历史统计数据
  {
    MutexLockGuard lock(historyMutex_);
    
    bandwidthHistory_.push_back(bandwidthStats_);
    if (bandwidthHistory_.size() > kHistorySize) {
      bandwidthHistory_.pop_front();
    }
    
    streamHistory_.push_back(streamStats_);
    if (streamHistory_.size() > kHistorySize) {
      streamHistory_.pop_front();
    }
    
    messageHistory_.push_back(messageStats_);
    if (messageHistory_.size() > kHistorySize) {
      messageHistory_.pop_front();
    }
  }
  
  // 生成并输出监控报告
  std::string report = generateReport();
  LOG_INFO << "Monitor Report:\n" << report;
  
  // 重置短期统计数据
  bandwidthStats_.bytesIn = 0;
  bandwidthStats_.bytesOut = 0;
  bandwidthStats_.packetsIn = 0;
  bandwidthStats_.packetsOut = 0;
  bandwidthStats_.lastUpdate = Timestamp::now();
}

std::string Monitor::generateReport() {
  Json::Value root;
  
  // 添加时间戳
  root["timestamp"] = Timestamp::now().toString();
  
  // 添加带宽统计
  Json::Value bandwidth;
  bandwidth["bytes_in"] = static_cast<Json::Int64>(bandwidthStats_.bytesIn.get());
  bandwidth["bytes_out"] = static_cast<Json::Int64>(bandwidthStats_.bytesOut.get());
  bandwidth["packets_in"] = static_cast<Json::Int64>(bandwidthStats_.packetsIn.get());
  bandwidth["packets_out"] = static_cast<Json::Int64>(bandwidthStats_.packetsOut.get());
  bandwidth["bitrate_in"] = static_cast<Json::Int64>((bandwidthStats_.bytesIn.get() * 8) / intervalSeconds_);
  bandwidth["bitrate_out"] = static_cast<Json::Int64>((bandwidthStats_.bytesOut.get() * 8) / intervalSeconds_);
  root["bandwidth"] = bandwidth;
  
  // 添加连接统计
  Json::Value connections;
  connections["total"] = static_cast<Json::Int64>(connectionStats_.totalConnections.get());
  connections["active"] = static_cast<Json::Int64>(connectionStats_.activeConnections.get());
  connections["new"] = static_cast<Json::Int64>(connectionStats_.newConnections.get());
  connections["closed"] = static_cast<Json::Int64>(connectionStats_.closedConnections.get());
  root["connections"] = connections;
  
  // 添加流统计
  Json::Value stream;
  stream["total_audio_packets"] = static_cast<Json::Int64>(streamStats_.totalAudioPackets.get());
  stream["total_video_packets"] = static_cast<Json::Int64>(streamStats_.totalVideoPackets.get());
  stream["missing_audio_packets"] = static_cast<Json::Int64>(streamStats_.missingAudioPackets.get());
  stream["missing_video_packets"] = static_cast<Json::Int64>(streamStats_.missingVideoPackets.get());
  stream["retransmitted_audio_packets"] = static_cast<Json::Int64>(streamStats_.retransmittedAudioPackets.get());
  stream["retransmitted_video_packets"] = static_cast<Json::Int64>(streamStats_.retransmittedVideoPackets.get());
  
  int64_t totalAudioPackets = streamStats_.totalAudioPackets.get();
  stream["audio_loss_rate"] = totalAudioPackets > 0 ? 
      static_cast<double>(streamStats_.missingAudioPackets.get()) / totalAudioPackets : 0.0;
  
  int64_t totalVideoPackets = streamStats_.totalVideoPackets.get();
  stream["video_loss_rate"] = totalVideoPackets > 0 ? 
      static_cast<double>(streamStats_.missingVideoPackets.get()) / totalVideoPackets : 0.0;
  
  stream["audio_delay_ms"] = totalAudioPackets > 0 ? 
      static_cast<double>(streamStats_.audioPacketDelay.get()) / totalAudioPackets / 1000.0 : 0.0;
  
  stream["video_delay_ms"] = totalVideoPackets > 0 ? 
      static_cast<double>(streamStats_.videoPacketDelay.get()) / totalVideoPackets / 1000.0 : 0.0;
  
  root["stream"] = stream;
  
  // 添加消息统计
  Json::Value message;
  message["total_text_messages"] = static_cast<Json::Int64>(messageStats_.totalTextMessages.get());
  message["cached_text_messages"] = static_cast<Json::Int64>(messageStats_.cachedTextMessages.get());
  message["delivered_text_messages"] = static_cast<Json::Int64>(messageStats_.deliveredTextMessages.get());
  message["retransmitted_text_messages"] = static_cast<Json::Int64>(messageStats_.retransmittedTextMessages.get());
  
  int64_t totalTextMessages = messageStats_.totalTextMessages.get();
  message["text_delay_ms"] = totalTextMessages > 0 ? 
      static_cast<double>(messageStats_.textMessageDelay.get()) / totalTextMessages / 1000.0 : 0.0;
  
  root["message"] = message;
  
  // 添加系统统计
  Json::Value system;
  system["cpu_usage_percent"] = static_cast<Json::Int64>(systemStats_.cpuUsage.get());
  system["memory_usage_percent"] = static_cast<Json::Int64>(systemStats_.memoryUsage.get());
  system["disk_usage_percent"] = static_cast<Json::Int64>(systemStats_.diskUsage.get());
  root["system"] = system;
  
  // 转换为JSON字符串
  Json::StyledWriter writer;
  return writer.write(root);
}
