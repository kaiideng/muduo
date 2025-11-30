// Copyright 2023, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include "examples/logcollector/LogCollector.h"
#include "examples/logcollector/crc32.h"
#include "muduo/base/Logging.h"
#include "muduo/base/TimeZone.h"
#include "muduo/net/Endian.h"
#include <sstream>
#include <algorithm>

using namespace muduo;
using namespace muduo::net;

// 日志格式：[级别] [模块] [时间戳] [内容] [CRC32]
// 示例：[INFO] [user-service] [1680000000000] [用户登录成功] [0x12345678]

LogCollector::LogCollector(EventLoop* loop, const InetAddress& listenAddr)
    : server_(loop, listenAddr, "LogCollector"),
      forwardThreadPool_("LogForwardThreadPool"),
      batchSize_(100),
      batchInterval_(1000), // 1秒
      lastForwardTime_(Timestamp::now()) {

  server_.setConnectionCallback(
      std::bind(&LogCollector::onConnection, this, _1));
  server_.setMessageCallback(
      std::bind(&LogCollector::onMessage, this, _1, _2, _3));

  // 启动转发线程池，默认4个线程
  forwardThreadPool_.start(4);
}

LogCollector::~LogCollector() {
  stop();
}

void LogCollector::start() {
  server_.start();
  LOG_INFO << "LogCollector started on " << server_.ipPort();
}

void LogCollector::stop() {
  server_.getLoop()->quit();
  forwardThreadPool_.stop();
  LOG_INFO << "LogCollector stopped";
}

void LogCollector::onConnection(const TcpConnectionPtr& conn) {
  if (conn->connected()) {
    LOG_INFO << "New connection from " << conn->peerAddress().toIpPort();
  } else {
    LOG_INFO << "Connection closed from " << conn->peerAddress().toIpPort();
  }
}

void LogCollector::onMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp time) {
  while (buf->readableBytes() > 0) {
    // 查找换行符，按行解析日志
    const char* eol = buf->findEOL();
    if (eol) {
      string line(buf->peek(), eol - buf->peek());
      buf->retrieveUntil(eol + 1);

      // 解析日志条目
      std::istringstream iss(line);
      string levelStr, module, timestampStr, content, crc32Str;

      // 解析格式：[级别] [模块] [时间戳] [内容] [CRC32]
      if (iss >> levelStr >> module >> timestampStr >> content >> crc32Str) {
        // 移除括号
        auto removeBrackets = [](string& str) {
          if (str.size() >= 2 && str.front() == '[' && str.back() == ']') {
            str = str.substr(1, str.size() - 2);
          }
        };

        removeBrackets(levelStr);
        removeBrackets(module);
        removeBrackets(timestampStr);
        removeBrackets(content);
        removeBrackets(crc32Str);

        // 解析日志级别
        LogLevel level = parseLogLevel(levelStr);

        // 解析时间戳
        uint64_t timestamp = std::stoull(timestampStr);

        // 解析CRC32
        uint32_t crc32 = 0;
        if (crc32Str.size() >= 2 && crc32Str.substr(0, 2) == "0x") {
          crc32 = std::stoul(crc32Str.substr(2), nullptr, 16);
        }

        // 验证数据完整性
        string dataToCheck = levelStr + module + timestampStr + content;
        uint32_t calculatedCrc32 = calculateCRC32(dataToCheck);

        if (calculatedCrc32 == crc32) {
          // 数据完整，添加到缓存
          LogEntry entry;
          entry.level = level;
          entry.module = module;
          entry.content = content;
          entry.timestamp = timestamp;
          entry.crc32 = crc32;

          { 
            MutexLockGuard lock(mutex_);
            LogCacheKey key(level, module);
            logCache_[key].push_back(entry);
          }

          // 检查是否需要触发批量转发
          checkAndForward();
        } else {
          LOG_WARN << "CRC32 check failed for log line: " << line;
        }
      } else {
        LOG_WARN << "Invalid log format: " << line;
      }
    } else {
      // 没有找到完整的日志行，等待更多数据
      break;
    }
  }
}

void LogCollector::checkAndForward() {
  Timestamp now = Timestamp::now();
  int64_t timeSinceLastForward = now.microSecondsSinceEpoch() - lastForwardTime_.microSecondsSinceEpoch();

  { 
    MutexLockGuard lock(mutex_);
    size_t totalLogs = 0;
    for (auto& pair : logCache_) {
      totalLogs += pair.second.size();
    }

    // 如果日志数量达到阈值或时间间隔超过阈值，则触发转发
    if (totalLogs >= batchSize_ || timeSinceLastForward >= batchInterval_ * 1000) {
      forwardLogs();
      lastForwardTime_ = now;
    }
  }
}

void LogCollector::forwardLogs() {
  // 复制缓存中的日志数据，避免长时间持有锁
  std::map<LogCacheKey, std::vector<LogEntry>> logsToForward;
  { 
    MutexLockGuard lock(mutex_);
    logsToForward.swap(logCache_);
  }

  // 将日志转发任务提交到线程池
  forwardThreadPool_.run([this, logsToForward]() {
    for (auto& pair : logsToForward) {
      const std::vector<LogEntry>& entries = pair.second;
      if (!entries.empty() && forwardCallback_) {
        forwardCallback_(entries);
      }
    }
  });
}

LogLevel LogCollector::parseLogLevel(const std::string& levelStr) {
  if (levelStr == "DEBUG") {
    return LogLevel::DEBUG;
  } else if (levelStr == "INFO") {
    return LogLevel::INFO;
  } else if (levelStr == "WARN") {
    return LogLevel::WARN;
  } else if (levelStr == "ERROR") {
    return LogLevel::ERROR;
  } else if (levelStr == "FATAL") {
    return LogLevel::FATAL;
  } else {
    // 默认级别为INFO
    return LogLevel::INFO;
  }
}

uint32_t LogCollector::calculateCRC32(const std::string& data) {
  return calculate_crc32(data);
}
