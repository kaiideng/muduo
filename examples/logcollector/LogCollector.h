// Copyright 2023, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#ifndef MUDUO_EXAMPLES_LOGCOLLECTOR_LOGCOLLECTOR_H
#define MUDUO_EXAMPLES_LOGCOLLECTOR_LOGCOLLECTOR_H

#include "muduo/base/ThreadPool.h"
#include "muduo/net/TcpServer.h"
#include "muduo/base/Mutex.h"
#include "muduo/base/Atomic.h"
#include <map>
#include <string>
#include <vector>
#include <functional>

namespace muduo {
namespace net {

// 日志级别
enum class LogLevel {
  DEBUG,
  INFO,
  WARN,
  ERROR,
  FATAL
};

// 日志条目
struct LogEntry {
  LogLevel level;
  std::string module;
  std::string content;
  uint64_t timestamp; // 毫秒时间戳
  uint32_t crc32;     // 数据完整性校验
};

// 日志缓存键（级别+模块）
typedef std::pair<LogLevel, std::string> LogCacheKey;

// 日志采集转发服务
class LogCollector : noncopyable {
public:
  typedef std::function<void(const std::vector<LogEntry>& entries)> ForwardCallback;

  LogCollector(EventLoop* loop, const InetAddress& listenAddr);
  ~LogCollector();

  void start();
  void stop();

  // 设置转发回调（由用户实现，用于转发至后端存储）
  void setForwardCallback(const ForwardCallback& cb) {
    forwardCallback_ = cb;
  }

  // 设置批量转发的日志数量阈值
  void setBatchSize(size_t size) {
    batchSize_ = size;
  }

  // 设置批量转发的时间间隔（毫秒）
  void setBatchInterval(int64_t interval) {
    batchInterval_ = interval;
  }

private:
  void onConnection(const TcpConnectionPtr& conn);
  void onMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp time);
  void forwardLogs();
  LogLevel parseLogLevel(const std::string& levelStr);
  uint32_t calculateCRC32(const std::string& data);

  TcpServer server_;
  ThreadPool forwardThreadPool_;
  ForwardCallback forwardCallback_;

  size_t batchSize_;           // 批量转发的日志数量阈值
  int64_t batchInterval_;      // 批量转发的时间间隔（毫秒）
  Timestamp lastForwardTime_;  // 上次转发的时间

  MutexLock mutex_;
  std::map<LogCacheKey, std::vector<LogEntry>> logCache_ GUARDED_BY(mutex_);
};

} // namespace net
} // namespace muduo

#endif // MUDUO_EXAMPLES_LOGCOLLECTOR_LOGCOLLECTOR_H