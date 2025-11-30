// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#ifndef MUDUO_EXAMPLES_LOGCOLLECTOR_LOGCOLLECTORSERVER_H
#define MUDUO_EXAMPLES_LOGCOLLECTOR_LOGCOLLECTORSERVER_H

#include "muduo/base/ThreadPool.h"
#include "muduo/net/TcpServer.h"
#include "muduo/net/Buffer.h"
#include "muduo/base/Mutex.h"
#include <unordered_map>
#include <queue>
#include <string>
#include <memory>

namespace muduo {
namespace net {

// 日志级别
enum class LogLevel {
  DEBUG = 0,
  INFO,
  WARN,
  ERROR,
  FATAL
};

// 日志条目
struct LogEntry {
  std::string module;    // 业务模块
  LogLevel level;        // 日志级别
  std::string content;   // 日志内容
  Timestamp timestamp;   // 时间戳
  std::string source;    // 源服务器IP
  uint64_t sequence;     // 序列号，用于断点续传
};

// 日志缓存队列
class LogQueue {
public:
  LogQueue() = default;
  ~LogQueue() = default;

  void push(const LogEntry& entry);
  bool pop(LogEntry& entry);
  size_t size() const;
  bool empty() const;

private:
  mutable MutexLock mutex_;
  std::queue<LogEntry> queue_ GUARDED_BY(mutex_);
};

// 日志采集转发服务
class LogCollectorServer : noncopyable {
public:
  LogCollectorServer(EventLoop* loop, const InetAddress& listenAddr);
  ~LogCollectorServer();

  void start();

private:
  void onConnection(const TcpConnectionPtr& conn);
  void onMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp time);
  void forwardLogs();
  void processLogEntry(const LogEntry& entry);
  LogLevel parseLogLevel(const std::string& levelStr);

  TcpServer server_;
  ThreadPool threadPool_;  // 用于异步转发日志
  
  // 按日志级别和业务模块分类缓存
  mutable MutexLock mutex_;
  std::unordered_map<std::string, std::unordered_map<LogLevel, std::shared_ptr<LogQueue>>> logCaches_ GUARDED_BY(mutex_);
  
  // 断点续传相关
  std::unordered_map<std::string, uint64_t> lastSequenceMap_;  // 记录每个源服务器的最后一条日志序列号
};

}  // namespace net
}  // namespace muduo

#endif  // MUDUO_EXAMPLES_LOGCOLLECTOR_LOGCOLLECTORSERVER_H
