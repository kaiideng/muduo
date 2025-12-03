#ifndef IOT_MESSAGE_PROXY_H
#define IOT_MESSAGE_PROXY_H

#include "muduo/base/noncopyable.h"
#include "muduo/base/Timestamp.h"
#include "muduo/base/Logging.h"
#include "muduo/net/TcpServer.h"
#include "muduo/net/EventLoop.h"
#include "muduo/net/InetAddress.h"
#include <string>
#include <map>
#include <queue>
#include <vector>
#include <mutex>
#include <condition_variable>
#include <memory>
#include <functional>

namespace iot {

// 消息优先级定义
enum class MessagePriority {
  LOW = 0,      // 普通消息，≤200ms延迟
  MEDIUM = 1,   // 中等优先级
  HIGH = 2,     // 高优先级
  EMERGENCY = 3 // 紧急告警，≤50ms延迟
};

// 终端类型定义
enum class TerminalType {
  VEHICLE = 0,    // 车载终端
  ROADSIDE = 1,   // 路侧设备
  CLOUD = 2       // 云平台
};

// 地理位置信息
struct Location {
  double latitude;   // 纬度
  double longitude;  // 经度
  double altitude;   // 海拔（可选）
  muduo::Timestamp timestamp; // 时间戳
};

// 终端信息
struct TerminalInfo {
  std::string terminalId;
  TerminalType type;
  Location location;
  muduo::Timestamp lastActiveTime;
  bool isConnected;
  muduo::net::TcpConnectionPtr connection;
};

// 消息结构
struct Message {
  std::string messageId;
  std::string sourceId;
  std::string targetId;
  MessagePriority priority;
  TerminalType sourceType;
  TerminalType targetType;
  std::string content;
  muduo::Timestamp createTime;
  muduo::Timestamp receiveTime;
  Location sourceLocation;
  bool isCompressed;
  bool isDelivered;
};

// 优先级消息队列（紧急消息优先）
template <typename T>
class PriorityQueue {
public:
  void push(const T& item, MessagePriority priority) {
    std::lock_guard<std::mutex> lock(mutex_);
    queues_[static_cast<int>(priority)].push(item);
    cond_.notify_one();
  }

  bool pop(T& item) {
    std::unique_lock<std::mutex> lock(mutex_);
    cond_.wait(lock, [this] { return !isEmpty(); });
    
    // 从最高优先级开始查找
    for (int p = static_cast<int>(MessagePriority::EMERGENCY); 
         p >= static_cast<int>(MessagePriority::LOW); --p) {
      if (!queues_[p].empty()) {
        item = queues_[p].front();
        queues_[p].pop();
        return true;
      }
    }
    return false;
  }

  bool isEmpty() const {
    for (int p = 0; p <= static_cast<int>(MessagePriority::EMERGENCY); ++p) {
      if (!queues_[p].empty()) {
        return false;
      }
    }
    return true;
  }

  size_t size() const {
    size_t total = 0;
    for (int p = 0; p <= static_cast<int>(MessagePriority::EMERGENCY); ++p) {
      total += queues_[p].size();
    }
    return total;
  }

private:
  mutable std::mutex mutex_;
  std::condition_variable cond_;
  std::queue<T> queues_[4]; // 4个优先级队列
};

// 车联网消息代理主类
class IoTMessageProxy : public muduo::noncopyable {
public:
  typedef std::shared_ptr<IoTMessageProxy> Ptr;
  typedef std::function<void(const Message&)> MessageDispatchCallback;
  typedef std::function<void(const TerminalInfo&)> TerminalStatusCallback;

  IoTMessageProxy(muduo::net::EventLoop* loop,
                  const muduo::net::InetAddress& listenAddr,
                  const std::string& name = "IoTMessageProxy");

  ~IoTMessageProxy();

  void start();
  void stop();

  // 设置回调函数
  void setMessageDispatchCallback(const MessageDispatchCallback& cb) {
    messageDispatchCallback_ = cb;
  }

  void setTerminalStatusCallback(const TerminalStatusCallback& cb) {
    terminalStatusCallback_ = cb;
  }

  // 发送消息
  void sendMessage(const Message& msg);

  // 注册终端
  void registerTerminal(const std::string& terminalId,
                        TerminalType type,
                        const Location& location,
                        const muduo::net::TcpConnectionPtr& conn);

  // 注销终端
  void unregisterTerminal(const std::string& terminalId);

  // 更新终端位置
  void updateTerminalLocation(const std::string& terminalId,
                              const Location& location);

  // 获取终端信息
  bool getTerminalInfo(const std::string& terminalId,
                       TerminalInfo& info) const;

  // 获取所有终端列表
  std::vector<TerminalInfo> getAllTerminals() const;

  // 统计信息
  struct Statistics {
    uint64_t totalConnections = 0;
    uint64_t currentConnections = 0;
    uint64_t totalMessages = 0;
    uint64_t messagesByPriority[4] = {0, 0, 0, 0};
    uint64_t compressedMessages = 0;
    uint64_t bytesSent = 0;
    uint64_t bytesReceived = 0;
    double avgCompressionRatio = 0.0;
  };

  Statistics getStatistics() const;

private:
  void onConnection(const muduo::net::TcpConnectionPtr& conn);
  void onMessage(const muduo::net::TcpConnectionPtr& conn,
                 muduo::net::Buffer* buf,
                 muduo::Timestamp receiveTime);
  void onWriteComplete(const muduo::net::TcpConnectionPtr& conn);

  void processMessage(const Message& msg);
  void dispatchMessage(const Message& msg);
  void routeMessage(const Message& msg);
  std::string serializeMessage(const Message& msg);
  bool deserializeMessage(const std::string& data, Message& msg);
  std::string compressMessage(const std::string& data);
  std::string decompressMessage(const std::string& data);

  void startDispatchThread();
  void dispatchThreadFunc();

  void updateStatistics(const Message& msg);

  muduo::net::TcpServer server_;
  muduo::net::EventLoop* loop_;

  // 终端管理
  mutable std::mutex terminalsMutex_;
  std::map<std::string, TerminalInfo> terminals_;

  // 消息队列
  PriorityQueue<Message> messageQueue_;
  std::atomic<bool> running_;
  std::unique_ptr<std::thread> dispatchThread_;

  // 回调函数
  MessageDispatchCallback messageDispatchCallback_;
  TerminalStatusCallback terminalStatusCallback_;

  // 统计信息
  mutable std::mutex statsMutex_;
  Statistics stats_;
};

} // namespace iot

#endif // IOT_MESSAGE_PROXY_H
