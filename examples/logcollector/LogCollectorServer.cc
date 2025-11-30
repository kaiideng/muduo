// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include "examples/logcollector/LogCollectorServer.h"
#include "muduo/base/Logging.h"
#include "muduo/base/TimeZone.h"
#include <sstream>
#include <algorithm>

using namespace muduo;
using namespace muduo::net;

// LogQueue 实现
void LogQueue::push(const LogEntry& entry) {
  MutexLockGuard lock(mutex_);
  queue_.push(entry);
}

bool LogQueue::pop(LogEntry& entry) {
  MutexLockGuard lock(mutex_);
  if (queue_.empty()) {
    return false;
  }
  entry = queue_.front();
  queue_.pop();
  return true;
}

size_t LogQueue::size() const {
  MutexLockGuard lock(mutex_);
  return queue_.size();
}

bool LogQueue::empty() const {
  MutexLockGuard lock(mutex_);
  return queue_.empty();
}

// LogCollectorServer 实现
LogCollectorServer::LogCollectorServer(EventLoop* loop, const InetAddress& listenAddr)
  : server_(loop, listenAddr, "LogCollectorServer"),
    threadPool_("LogForwardThreadPool") {
  server_.setConnectionCallback(
      std::bind(&LogCollectorServer::onConnection, this, _1));
  server_.setMessageCallback(
      std::bind(&LogCollectorServer::onMessage, this, _1, _2, _3));
  threadPool_.start(4);  // 启动4个线程用于转发日志
  
  // 定时转发日志，每5秒一次
  loop->runEvery(5.0, std::bind(&LogCollectorServer::forwardLogs, this));
}

LogCollectorServer::~LogCollectorServer() {
  threadPool_.stop();
}

void LogCollectorServer::start() {
  server_.start();
}

void LogCollectorServer::onConnection(const TcpConnectionPtr& conn) {
  LOG_INFO << "LogCollectorServer - " << conn->peerAddress().toIpPort() << " -> "
           << conn->localAddress().toIpPort() << " is "
           << (conn->connected() ? "UP" : "DOWN");
  
  if (conn->connected()) {
    // 新连接建立，初始化该源服务器的最后序列号为0
    std::string source = conn->peerAddress().toIp();
    MutexLockGuard lock(mutex_);
    lastSequenceMap_[source] = 0;
  }
}

void LogCollectorServer::onMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp time) {
  std::string source = conn->peerAddress().toIp();
  
  // 解析日志条目，假设日志格式为：模块|级别|内容|时间戳|序列号
  while (true) {
    const char* crlf = buf->findCRLF();
    if (crlf == nullptr) {
      break;
    }
    
    StringPiece line(buf->peek(), crlf - buf->peek());
    
    // 解析日志行
    std::string lineStr(line.data(), line.size());
    std::istringstream iss(lineStr);
    std::string module, levelStr, content, timestampStr, sequenceStr;
    
    if (std::getline(iss, module, '|') &&
        std::getline(iss, levelStr, '|') &&
        std::getline(iss, content, '|') &&
        std::getline(iss, timestampStr, '|') &&
        std::getline(iss, sequenceStr, '|')) {
      
      LogEntry entry;
      entry.module = module;
      entry.level = parseLogLevel(levelStr);
      entry.content = content;
      entry.timestamp = Timestamp(static_cast<int64_t>(std::stoll(timestampStr)));
      entry.source = source;
      entry.sequence = std::stoull(sequenceStr);
      
      // 断点续传检查
      MutexLockGuard lock(mutex_);
      auto it = lastSequenceMap_.find(source);
      if (it != lastSequenceMap_.end() && entry.sequence <= it->second) {
        // 已经处理过的日志，跳过
        LOG_WARN << "Duplicate log entry from " << source << ", sequence: " << entry.sequence;
      } else {
        // 缓存日志条目
        std::string cacheKey = module;
        if (logCaches_[cacheKey].find(entry.level) == logCaches_[cacheKey].end()) {
          logCaches_[cacheKey][entry.level] = std::make_shared<LogQueue>();
        }
        logCaches_[cacheKey][entry.level]->push(entry);
        
        // 更新最后序列号
        if (it != lastSequenceMap_.end()) {
          it->second = entry.sequence;
        }
      }
    } else {
      LOG_ERROR << "Invalid log format from " << source << ": " << lineStr;
    }
    
    buf->retrieveUntil(crlf + 2);
  }
}

void LogCollectorServer::forwardLogs() {
  MutexLockGuard lock(mutex_);
  
  // 遍历所有缓存的日志队列
  for (auto& modulePair : logCaches_) {
    const std::string& module = modulePair.first;
    
    for (auto& levelPair : modulePair.second) {
      LogLevel level = levelPair.first;
      std::shared_ptr<LogQueue> queue = levelPair.second;
      
      // 如果队列不为空，提交到线程池转发
      if (!queue->empty()) {
        threadPool_.run(std::bind(&LogCollectorServer::processLogEntry, this, std::placeholders::_1),
                       // 这里需要传递队列中的日志条目，暂时简化为处理整个队列
                       // 实际实现中应该批量取出多条日志
                       ); 
      }
    }
  }
}

void LogCollectorServer::processLogEntry(const LogEntry& entry) {
  // 这里实现日志转发逻辑，例如发送到后端存储集群
  // 暂时简化为打印日志
  LOG_INFO << "Forwarding log - Module: " << entry.module
           << ", Level: " << static_cast<int>(entry.level)
           << ", Source: " << entry.source
           << ", Sequence: " << entry.sequence
           << ", Content: " << entry.content;
  
  // 实际实现中应该在这里添加数据完整性校验和转发逻辑
  // 例如计算日志内容的哈希值，与后端存储确认接收
}

LogLevel LogCollectorServer::parseLogLevel(const std::string& levelStr) {
  if (levelStr == "DEBUG" || levelStr == "debug") {
    return LogLevel::DEBUG;
  } else if (levelStr == "INFO" || levelStr == "info") {
    return LogLevel::INFO;
  } else if (levelStr == "WARN" || levelStr == "warn" || levelStr == "WARNING" || levelStr == "warning") {
    return LogLevel::WARN;
  } else if (levelStr == "ERROR" || levelStr == "error") {
    return LogLevel::ERROR;
  } else if (levelStr == "FATAL" || levelStr == "fatal") {
    return LogLevel::FATAL;
  } else {
    return LogLevel::INFO;  // 默认INFO级别
  }
}
