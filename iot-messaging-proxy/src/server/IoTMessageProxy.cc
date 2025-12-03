#include "iot-proxy/IoTMessageProxy.h"
#include "muduo/base/Logging.h"
#include "muduo/base/Thread.h"
#include "muduo/net/Buffer.h"
#include "muduo/net/Endian.h"
#include <zlib.h>
#include <sstream>
#include <iomanip>
#include <cstdlib>

using namespace muduo;
using namespace muduo::net;

namespace iot {

namespace {

const size_t kMaxMessageSize = 1024 * 1024; // 1MB
const int kCompressionLevel = Z_DEFAULT_COMPRESSION;
const int kDispatchThreadCount = 4;

// 序列化辅助函数
std::string encodeDouble(double value) {
  std::ostringstream oss;
  oss << std::fixed << std::setprecision(6) << value;
  return oss.str();
}

double decodeDouble(const std::string& str) {
  return std::atof(str.c_str());
}

std::string encodeTimestamp(Timestamp ts) {
  return std::to_string(ts.microSecondsSinceEpoch());
}

Timestamp decodeTimestamp(const std::string& str) {
  return Timestamp(std::stoll(str));
}

std::string encodePriority(MessagePriority priority) {
  return std::to_string(static_cast<int>(priority));
}

MessagePriority decodePriority(const std::string& str) {
  return static_cast<MessagePriority>(std::stoi(str));
}

std::string encodeTerminalType(TerminalType type) {
  return std::to_string(static_cast<int>(type));
}

TerminalType decodeTerminalType(const std::string& str) {
  return static_cast<TerminalType>(std::stoi(str));
}

} // namespace

IoTMessageProxy::IoTMessageProxy(EventLoop* loop,
                                 const InetAddress& listenAddr,
                                 const std::string& name)
  : server_(loop, listenAddr, name),
    loop_(loop),
    running_(false) {
  
  server_.setConnectionCallback(
      std::bind(&IoTMessageProxy::onConnection, this, _1));
  server_.setMessageCallback(
      std::bind(&IoTMessageProxy::onMessage, this, _1, _2, _3));
  server_.setWriteCompleteCallback(
      std::bind(&IoTMessageProxy::onWriteComplete, this, _1));
  
  // 设置高并发参数
  server_.setThreadNum(8); // 8个IO线程，支持15万+连接
}

IoTMessageProxy::~IoTMessageProxy() {
  stop();
}

void IoTMessageProxy::start() {
  LOG_INFO << "Starting IoT Message Proxy on " << server_.ipPort();
  running_ = true;
  startDispatchThread();
  server_.start();
}

void IoTMessageProxy::stop() {
  running_ = false;
  if (dispatchThread_) {
    dispatchThread_->join();
    dispatchThread_.reset();
  }
  server_.stop();
}

void IoTMessageProxy::sendMessage(const Message& msg) {
  std::lock_guard<std::mutex> lock(terminalsMutex_);
  auto it = terminals_.find(msg.targetId);
  if (it != terminals_.end() && it->second.isConnected) {
    std::string data = serializeMessage(msg);
    it->second.connection->send(data);
    
    // 更新统计
    std::lock_guard<std::mutex> statsLock(statsMutex_);
    stats_.bytesSent += data.size();
  } else {
    // 目标终端离线，需要存储待补发
    LOG_WARN << "Target terminal " << msg.targetId << " is offline, message queued for later delivery";
    messageQueue_.push(msg, msg.priority);
  }
}

void IoTMessageProxy::registerTerminal(const std::string& terminalId,
                                       TerminalType type,
                                       const Location& location,
                                       const TcpConnectionPtr& conn) {
  std::lock_guard<std::mutex> lock(terminalsMutex_);
  
  TerminalInfo info;
  info.terminalId = terminalId;
  info.type = type;
  info.location = location;
  info.lastActiveTime = Timestamp::now();
  info.isConnected = true;
  info.connection = conn;
  
  terminals_[terminalId] = info;
  
  std::lock_guard<std::mutex> statsLock(statsMutex_);
  stats_.currentConnections++;
  stats_.totalConnections++;
  
  LOG_INFO << "Terminal " << terminalId << " registered (type: " 
           << static_cast<int>(type) << ")";
  
  if (terminalStatusCallback_) {
    terminalStatusCallback_(info);
  }
}

void IoTMessageProxy::unregisterTerminal(const std::string& terminalId) {
  std::lock_guard<std::mutex> lock(terminalsMutex_);
  auto it = terminals_.find(terminalId);
  if (it != terminals_.end()) {
    it->second.isConnected = false;
    it->second.connection.reset();
    
    std::lock_guard<std::mutex> statsLock(statsMutex_);
    stats_.currentConnections--;
    
    LOG_INFO << "Terminal " << terminalId << " unregistered";
    
    if (terminalStatusCallback_) {
      terminalStatusCallback_(it->second);
    }
  }
}

void IoTMessageProxy::updateTerminalLocation(const std::string& terminalId,
                                             const Location& location) {
  std::lock_guard<std::mutex> lock(terminalsMutex_);
  auto it = terminals_.find(terminalId);
  if (it != terminals_.end()) {
    it->second.location = location;
    it->second.lastActiveTime = Timestamp::now();
    LOG_DEBUG << "Terminal " << terminalId << " location updated: " 
              << location.latitude << ", " << location.longitude;
  }
}

bool IoTMessageProxy::getTerminalInfo(const std::string& terminalId,
                                      TerminalInfo& info) const {
  std::lock_guard<std::mutex> lock(terminalsMutex_);
  auto it = terminals_.find(terminalId);
  if (it != terminals_.end()) {
    info = it->second;
    return true;
  }
  return false;
}

std::vector<TerminalInfo> IoTMessageProxy::getAllTerminals() const {
  std::lock_guard<std::mutex> lock(terminalsMutex_);
  std::vector<TerminalInfo> result;
  for (const auto& pair : terminals_) {
    result.push_back(pair.second);
  }
  return result;
}

IoTMessageProxy::Statistics IoTMessageProxy::getStatistics() const {
  std::lock_guard<std::mutex> lock(statsMutex_);
  return stats_;
}

void IoTMessageProxy::onConnection(const TcpConnectionPtr& conn) {
  LOG_INFO << "Connection " << conn->name() 
           << (conn->connected() ? " UP" : " DOWN");
  
  if (!conn->connected()) {
    // 连接断开，查找对应的终端并注销
    std::lock_guard<std::mutex> lock(terminalsMutex_);
    for (auto it = terminals_.begin(); it != terminals_.end(); ) {
      if (it->second.connection == conn) {
        LOG_INFO << "Terminal " << it->first << " disconnected";
        it->second.isConnected = false;
        it->second.connection.reset();
        
        std::lock_guard<std::mutex> statsLock(statsMutex_);
        stats_.currentConnections--;
        
        if (terminalStatusCallback_) {
          terminalStatusCallback_(it->second);
        }
        it = terminals_.erase(it);
      } else {
        ++it;
      }
    }
  }
}

void IoTMessageProxy::onMessage(const TcpConnectionPtr& conn,
                                Buffer* buf,
                                Timestamp receiveTime) {
  while (buf->readableBytes() > 0) {
    // 读取消息长度（4字节大端）
    if (buf->readableBytes() < 4) {
      break;
    }
    
    int32_t len = sockets::networkToHost32(*static_cast<const int32_t*>(buf->peek()));
    if (len <= 0 || len > static_cast<int32_t>(kMaxMessageSize)) {
      LOG_ERROR << "Invalid message length: " << len;
      conn->shutdown();
      return;
    }
    
    if (buf->readableBytes() < static_cast<size_t>(4 + len)) {
      break;
    }
    
    buf->retrieve(4);
    std::string data(buf->peek(), len);
    buf->retrieve(len);
    
    // 更新统计
    std::lock_guard<std::mutex> statsLock(statsMutex_);
    stats_.bytesReceived += data.size();
    
    Message msg;
    if (deserializeMessage(data, msg)) {
      msg.receiveTime = receiveTime;
      processMessage(msg);
    } else {
      LOG_ERROR << "Failed to deserialize message";
    }
  }
}

void IoTMessageProxy::onWriteComplete(const TcpConnectionPtr& conn) {
  // 写入完成回调，可以用于流量控制
  LOG_TRACE << "Write complete for connection " << conn->name();
}

void IoTMessageProxy::processMessage(const Message& msg) {
  LOG_DEBUG << "Processing message from " << msg.sourceId 
            << " to " << msg.targetId 
            << " (priority: " << static_cast<int>(msg.priority) << ")";
  
  // 更新统计
  updateStatistics(msg);
  
  // 如果是终端注册或位置更新消息
  if (msg.targetId == "PROXY_REGISTER") {
    TerminalType type = decodeTerminalType(msg.content);
    Location loc;
    loc.latitude = 0.0;
    loc.longitude = 0.0;
    loc.timestamp = Timestamp::now();
    registerTerminal(msg.sourceId, type, loc, msg.connection.lock());
    return;
  } else if (msg.targetId == "PROXY_LOCATION") {
    // 解析位置信息
    size_t commaPos = msg.content.find(',');
    if (commaPos != std::string::npos) {
      Location loc;
      loc.latitude = decodeDouble(msg.content.substr(0, commaPos));
      loc.longitude = decodeDouble(msg.content.substr(commaPos + 1));
      loc.timestamp = Timestamp::now();
      updateTerminalLocation(msg.sourceId, loc);
    }
    return;
  }
  
  // 普通消息，加入优先级队列
  messageQueue_.push(msg, msg.priority);
}

void IoTMessageProxy::dispatchMessage(const Message& msg) {
  LOG_DEBUG << "Dispatching message from " << msg.sourceId 
            << " to " << msg.targetId;
  
  routeMessage(msg);
  
  if (messageDispatchCallback_) {
    messageDispatchCallback_(msg);
  }
}

void IoTMessageProxy::routeMessage(const Message& msg) {
  // 基于位置的智能路由
  if (msg.targetType == TerminalType::VEHICLE) {
    // 目标是车辆，根据地理位置查找最近的路侧设备或直接发送
    sendMessage(msg);
  } else if (msg.targetType == TerminalType::ROADSIDE) {
    // 目标是路侧设备
    sendMessage(msg);
  } else if (msg.targetType == TerminalType::CLOUD) {
    // 目标是云平台，直接发送
    sendMessage(msg);
  } else {
    LOG_WARN << "Unknown target type: " << static_cast<int>(msg.targetType);
  }
}

std::string IoTMessageProxy::serializeMessage(const Message& msg) {
  std::ostringstream oss;
  
  // 消息格式: field1|field2|field3|...
  oss << msg.messageId << "|"
      << msg.sourceId << "|"
      << msg.targetId << "|"
      << encodePriority(msg.priority) << "|"
      << encodeTerminalType(msg.sourceType) << "|"
      << encodeTerminalType(msg.targetType) << "|"
      << (msg.isCompressed ? "1" : "0") << "|"
      << encodeTimestamp(msg.createTime) << "|"
      << encodeDouble(msg.sourceLocation.latitude) << "|"
      << encodeDouble(msg.sourceLocation.longitude) << "|"
      << encodeDouble(msg.sourceLocation.altitude) << "|"
      << msg.content;
  
  std::string data = oss.str();
  
  // 压缩消息（如果需要）
  if (msg.priority != MessagePriority::EMERGENCY && data.size() > 1024) {
    std::string compressed = compressMessage(data);
    if (compressed.size() < data.size() * 0.8) { // 压缩率超过20%才使用
      return compressed;
    }
  }
  
  return data;
}

bool IoTMessageProxy::deserializeMessage(const std::string& data, Message& msg) {
  try {
    std::string decompressed = data;
    
    // 检查是否是压缩数据
    if (!data.empty() && data[0] == 0x78) { // zlib压缩标识
      decompressed = decompressMessage(data);
      msg.isCompressed = true;
    } else {
      msg.isCompressed = false;
    }
    
    std::istringstream iss(decompressed);
    std::string field;
    int fieldIndex = 0;
    
    while (std::getline(iss, field, '|')) {
      switch (fieldIndex) {
        case 0: msg.messageId = field; break;
        case 1: msg.sourceId = field; break;
        case 2: msg.targetId = field; break;
        case 3: msg.priority = decodePriority(field); break;
        case 4: msg.sourceType = decodeTerminalType(field); break;
        case 5: msg.targetType = decodeTerminalType(field); break;
        case 6: msg.isCompressed = (field == "1"); break;
        case 7: msg.createTime = decodeTimestamp(field); break;
        case 8: msg.sourceLocation.latitude = decodeDouble(field); break;
        case 9: msg.sourceLocation.longitude = decodeDouble(field); break;
        case 10: msg.sourceLocation.altitude = decodeDouble(field); break;
        case 11: msg.content = field; break;
        default: break;
      }
      fieldIndex++;
    }
    
    return fieldIndex >= 12;
  } catch (...) {
    LOG_ERROR << "Exception during message deserialization";
    return false;
  }
}

std::string IoTMessageProxy::compressMessage(const std::string& data) {
  uLongf compressedSize = compressBound(data.size());
  std::vector<char> compressed(compressedSize);
  
  int result = compress2(reinterpret_cast<Bytef*>(compressed.data()),
                        &compressedSize,
                        reinterpret_cast<const Bytef*>(data.data()),
                        data.size(),
                        kCompressionLevel);
  
  if (result != Z_OK) {
    LOG_ERROR << "Compression failed: " << result;
    return data;
  }
  
  return std::string(compressed.data(), compressedSize);
}

std::string IoTMessageProxy::decompressMessage(const std::string& data) {
  uLongf decompressedSize = data.size() * 10; // 预估解压大小
  std::vector<char> decompressed(decompressedSize);
  
  int result = uncompress(reinterpret_cast<Bytef*>(decompressed.data()),
                         &decompressedSize,
                         reinterpret_cast<const Bytef*>(data.data()),
                         data.size());
  
  while (result == Z_BUF_ERROR) {
    decompressedSize *= 2;
    decompressed.resize(decompressedSize);
    result = uncompress(reinterpret_cast<Bytef*>(decompressed.data()),
                       &decompressedSize,
                       reinterpret_cast<const Bytef*>(data.data()),
                       data.size());
  }
  
  if (result != Z_OK) {
    LOG_ERROR << "Decompression failed: " << result;
    return data;
  }
  
  return std::string(decompressed.data(), decompressedSize);
}

void IoTMessageProxy::startDispatchThread() {
  dispatchThread_.reset(new std::thread(
      std::bind(&IoTMessageProxy::dispatchThreadFunc, this)));
}

void IoTMessageProxy::dispatchThreadFunc() {
  CurrentThread::tid();
  LOG_INFO << "Message dispatch thread started (tid: " 
           << CurrentThread::tid() << ")";
  
  while (running_) {
    Message msg;
    if (messageQueue_.pop(msg)) {
      dispatchMessage(msg);
      
      // 检查延迟是否符合要求
      Timestamp now = Timestamp::now();
      int64_t delay = now.microSecondsSinceEpoch() - msg.createTime.microSecondsSinceEpoch();
      
      if (msg.priority == MessagePriority::EMERGENCY && delay > 50000) {
        LOG_WARN << "Emergency message delay exceeds 50ms: " 
                 << delay / 1000.0 << "ms";
      } else if (delay > 200000) {
        LOG_WARN << "Message delay exceeds 200ms: " 
                 << delay / 1000.0 << "ms";
      }
    } else {
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  }
  
  LOG_INFO << "Message dispatch thread stopped (tid: " 
           << CurrentThread::tid() << ")";
}

void IoTMessageProxy::updateStatistics(const Message& msg) {
  std::lock_guard<std::mutex> lock(statsMutex_);
  stats_.totalMessages++;
  int priority = static_cast<int>(msg.priority);
  if (priority >= 0 && priority < 4) {
    stats_.messagesByPriority[priority]++;
  }
  if (msg.isCompressed) {
    stats_.compressedMessages++;
  }
}

} // namespace iot
