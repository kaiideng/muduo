// Copyright 2024, Your Name. All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include "MediaProxy.h"
#include "muduo/base/Logging.h"
#include "muduo/net/InetAddress.h"
#include <algorithm>

using namespace muduo;
using namespace muduo::net;

namespace {
const size_t kHeaderSize = sizeof(MessageHeader);
const size_t kMaxFragmentSize = 1400;

// 分片信息结构
struct ChunkInfo {
  std::string data;               // 分片数据
  Timestamp sendTime;             // 发送时间
  int retryCount;                 // 重传次数
  bool acknowledged;              // 是否已确认
  bool isMedia;                   // 是否为媒体分片
  uint32_t messageId;             // 所属消息ID
  uint16_t fragmentIndex;         // 分片索引

  ChunkInfo(std::string d, bool media, uint32_t msgId, uint16_t idx) 
    : data(std::move(d)), sendTime(Timestamp::now()), retryCount(0), 
      acknowledged(false), isMedia(media), messageId(msgId), fragmentIndex(idx) {}
};

// 连接上下文
  struct ConnectionContext {
    TcpConnectionPtr downstreamConn;    // 客户端连接
    TcpConnectionPtr upstreamConn;      // 上游服务器连接
    std::string clientId;               // 客户端ID
    std::string upstreamId;             // 上游服务器ID
    uint32_t nextMessageId;             // 下一个消息ID
    std::unordered_map<uint32_t, std::shared_ptr<MessageCache>> fragmentCache; // 分片缓存
    std::queue<FragmentInfo> textQueue; // 文本消息队列
    std::queue<FragmentInfo> mediaQueue; // 媒体消息队列
    std::queue<FragmentInfo> retransmitQueue; // 重传队列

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
    bool isSending;                 // 是否正在发送数据
    TimerId scheduleTimer;          // 调度定时器

    ConnectionContext() : nextMessageId(0), nextChunkId(0), maxCacheSize(1000), 
                          isClientConnected(false), isUpstreamConnected(false), isSending(false) {}
  };

// 分片信息结构
struct FragmentInfo {
  uint32_t messageId;
  uint16_t fragmentIndex;
  uint16_t totalFragments;
  std::shared_ptr<const std::string> data;
  uint64_t timestamp;
  MessageType type;
};

// 消息缓存结构
struct MessageCache {
  uint32_t messageId;
  MessageType type;
  uint64_t timestamp;
  uint16_t totalFragments;
  std::unordered_map<uint16_t, std::shared_ptr<const std::string>> fragments;

  bool isComplete() const {
    return fragments.size() == totalFragments;
  }
};

// 消息头结构
struct MessageHeader {
  uint32_t messageId;
  uint8_t type;
  uint32_t totalLength;
  uint16_t fragmentIndex;
  uint16_t totalFragments;
  uint64_t timestamp;
};

// 消息类型枚举
enum class MessageType {
  TEXT = 0,
  AUDIO = 1,
  VIDEO = 2,
  ACK = 3
};
}

MediaProxy::MediaProxy(EventLoop* loop, const ProxyConfig& config)
  : loop_(loop),
    config_(config),
    clientServer_(loop, InetAddress(config.listenPort), "MediaProxy", TcpServer::kReusePort) {
  
  clientServer_.setConnectionCallback(
      std::bind(&MediaProxy::onClientConnection, this, std::placeholders::_1));
  clientServer_.setMessageCallback(
      std::bind(&MediaProxy::onClientMessage, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
  clientServer_.setWriteCompleteCallback(
      std::bind(&MediaProxy::onClientWriteComplete, this, std::placeholders::_1));
  
  clientServer_.setThreadNum(config.threadPoolSize);
}

MediaProxy::~MediaProxy() {
  stop();
}

void MediaProxy::start() {
  LOG_INFO << "MediaProxy starting on port " << config_.listenPort;
  clientServer_.start();
}

void MediaProxy::stop() {
  clientServer_.stop();
}

void MediaProxy::onClientConnection(const TcpConnectionPtr& conn) {
  LOG_INFO << "Client connection " << conn->name() 
           << (conn->connected() ? " UP" : " DOWN");
  
  if (conn->connected()) {
    stats_.totalConnections.increment();
    stats_.activeConnections.increment();
    
    auto context = std::make_shared<ConnectionContext>();
    context->downstreamConn = conn;
    
    MutexLockGuard lock(mutex_);
    contexts_[conn->name()] = context;
    
    // 创建上游连接
    createUpstreamConnection(conn);
  } else {
    stats_.activeConnections.decrement();
    
    MutexLockGuard lock(mutex_);
    contexts_.erase(conn->name());
  }
}

void MediaProxy::createUpstreamConnection(const TcpConnectionPtr& clientConn) {
  auto context = getContext(clientConn);
  if (!context) return;
  
  InetAddress upstreamAddr(config_.upstreamHost, config_.upstreamPort);
  auto upstreamClient = std::make_shared<TcpClient>(
      clientConn->getLoop(), upstreamAddr, "UpstreamClient");
  
  upstreamClient->setConnectionCallback(
      std::bind(&MediaProxy::onUpstreamConnection, this, std::placeholders::_1));
  upstreamClient->setMessageCallback(
      std::bind(&MediaProxy::onUpstreamMessage, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
  upstreamClient->setWriteCompleteCallback(
      std::bind(&MediaProxy::onUpstreamWriteComplete, this, std::placeholders::_1));
  
  upstreamClient->connect();
  
  // 保存上游客户端对象到上下文
  clientConn->setContext(upstreamClient);
}

void MediaProxy::onUpstreamConnection(const TcpConnectionPtr& conn) {
  LOG_INFO << "Upstream connection " << conn->name() 
           << (conn->connected() ? " UP" : " DOWN");
  
  if (conn->connected()) {
    // 查找对应的客户端连接
    MutexLockGuard lock(mutex_);
    for (auto& pair : contexts_) {
      auto& context = pair.second;
      if (context->downstreamConn && 
          context->downstreamConn->getContext()) {
        auto upstreamClient = boost::any_cast<std::shared_ptr<TcpClient>>(context->downstreamConn->getContext());
        if (upstreamClient && upstreamClient->connection() == conn) {
          context->upstreamConn = conn;
          conn->setContext(context);
          // 启动调度定时器
          context->scheduleTimer = loop_->runEvery(0.01, std::bind(&MediaProxy::scheduleMessages, this, context));
          break;
        }
      }
    }
  } else {
    auto context = boost::any_cast<std::shared_ptr<ConnectionContext>>(conn->getContext());
    if (context && context->downstreamConn) {
      context->isUpstreamConnected = false;
      // 停止调度定时器
      if (context->scheduleTimer.valid()) {
        loop_->cancel(context->scheduleTimer);
      }
      context->downstreamConn->shutdown();
    }
  }
}

void MediaProxy::onClientMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp time) {
  auto context = getContext(conn);
  if (!context || !context->upstreamConn) {
    LOG_WARN << "No context or upstream connection for client message";
    return;
  }
  
  stats_.totalBytesReceived.add(buf->readableBytes());
  
  // 简化处理：假设前1字节是消息类型
  while (buf->readableBytes() > 0) {
    if (buf->readableBytes() < 1) {
      break; // 等待更多数据
    }
    
    uint8_t typeByte = static_cast<uint8_t>(buf->peek()[0]);
    MessageType type = static_cast<MessageType>(typeByte);
    
    // 跳过类型字节
    buf->retrieve(1);
    
    size_t dataSize = buf->readableBytes();
    if (dataSize == 0) {
      break;
    }
    
    std::string data(buf->peek(), dataSize);
    buf->retrieve(dataSize);
    
    fragmentAndSend(context->upstreamConn, type, data.data(), data.size(), time.microSecondsSinceEpoch());
    stats_.totalMessages.increment();
  }
}

void MediaProxy::onUpstreamMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp time) {
  auto context = boost::any_cast<std::shared_ptr<ConnectionContext>>(conn->getContext());
  if (!context || !context->downstreamConn) {
    LOG_WARN << "No context or downstream connection for upstream message";
    return;
  }
  
  stats_.totalBytesReceived.add(buf->readableBytes());
  
  // 解析消息头
  while (buf->readableBytes() >= kHeaderSize) {
    MessageHeader header;
    if (!deserializeHeader(buf->peek(), kHeaderSize, header)) {
      LOG_ERROR << "Failed to deserialize message header";
      conn->shutdown();
      return;
    }
    
    // 检查是否有足够的数据
    if (buf->readableBytes() < kHeaderSize + header.totalLength) {
      break; // 等待更多数据
    }
    
    // 提取分片数据
    buf->retrieve(kHeaderSize);
    std::string data(buf->peek(), header.totalLength);
    buf->retrieve(header.totalLength);
    
    FragmentInfo fragment;
    fragment.messageId = header.messageId;
    fragment.fragmentIndex = header.fragmentIndex;
    fragment.totalFragments = header.totalFragments;
    fragment.data = std::make_shared<const std::string>(std::move(data));
    fragment.timestamp = header.timestamp;
    fragment.type = header.type;
    
    processFragment(context->downstreamConn, fragment);
    stats_.totalMessages.increment();
  }
}

void MediaProxy::onClientWriteComplete(const TcpConnectionPtr& conn) {
  auto context = getContext(conn);
  if (context) {
    sendNextMessage(conn);
  }
}

void MediaProxy::onUpstreamWriteComplete(const TcpConnectionPtr& conn) {
  auto context = boost::any_cast<std::shared_ptr<ConnectionContext>>(conn->getContext());
  if (context && context->downstreamConn) {
    sendNextMessage(context->downstreamConn);
  }
}

void MediaProxy::fragmentAndSend(const TcpConnectionPtr& conn, MessageType type, 
                               const char* data, size_t length, uint64_t timestamp) {
  auto context = boost::any_cast<std::shared_ptr<ConnectionContext>>(conn->getContext());
  if (!context) return;
  
  uint32_t messageId = context->nextMessageId++;
  size_t fragmentSize = std::min(config_.fragmentSize, kMaxFragmentSize);
  size_t totalFragments = (length + fragmentSize - 1) / fragmentSize;
  
  for (uint16_t i = 0; i < totalFragments; ++i) {
    size_t start = i * fragmentSize;
    size_t end = std::min(start + fragmentSize, length);
    size_t currentSize = end - start;
    
    MessageHeader header;
    header.messageId = messageId;
    header.type = type;
    header.totalLength = currentSize;
    header.fragmentIndex = i;
    header.totalFragments = static_cast<uint16_t>(totalFragments);
    header.timestamp = timestamp;
    
    std::string headerStr;
    serializeHeader(header, headerStr);
    
    std::string fragmentData;
    fragmentData.reserve(kHeaderSize + currentSize);
    fragmentData.append(headerStr);
    fragmentData.append(data + start, currentSize);
    
    FragmentInfo fragment;
    fragment.messageId = messageId;
    fragment.fragmentIndex = i;
    fragment.totalFragments = static_cast<uint16_t>(totalFragments);
    fragment.data = std::make_shared<const std::string>(std::move(fragmentData));
    fragment.timestamp = timestamp;
    fragment.type = type;
    
    scheduleMessage(conn, fragment);
    
    // 调度重传
    if (type != MessageType::TEXT) { // 音视频流需要重传
      scheduleRetransmit(conn, fragment);
    }
  }
}

void MediaProxy::processFragment(const TcpConnectionPtr& conn, const FragmentInfo& fragment) {
  auto context = getContext(conn);
  if (!context) return;
  
  // 检查是否是ACK消息
  if (fragment.type == MessageType::ACK) {
    if (fragment.data->size() >= 6) { // messageId(4) + fragmentIndex(2)
      uint32_t messageId = *reinterpret_cast<const uint32_t*>(fragment.data->data());
      uint16_t fragmentIndex = *reinterpret_cast<const uint16_t*>(fragment.data->data() + 4);
      handleAck(conn, messageId, fragmentIndex);
    }
    return;
  }
  
  // 处理普通分片
  auto it = context->fragmentCache.find(fragment.messageId);
  std::shared_ptr<MessageCache> cache;
  
  if (it == context->fragmentCache.end()) {
    cache = std::make_shared<MessageCache>();
    cache->messageId = fragment.messageId;
    cache->type = fragment.type;
    cache->timestamp = fragment.timestamp;
    cache->totalFragments = fragment.totalFragments;
    context->fragmentCache[fragment.messageId] = cache;
  } else {
    cache = it->second;
  }
  
  // 检查是否已存在该分片
  if (cache->fragments.find(fragment.fragmentIndex) == cache->fragments.end()) {
    cache->fragments[fragment.fragmentIndex] = fragment.data;
    
    // 发送ACK
    std::string ackData;
    ackData.reserve(6);
    ackData.append(reinterpret_cast<const char*>(&fragment.messageId), 4);
    ackData.append(reinterpret_cast<const char*>(&fragment.fragmentIndex), 2);
    
    fragmentAndSend(context->upstreamConn, MessageType::ACK, 
                   ackData.data(), ackData.size(), Timestamp::now().microSecondsSinceEpoch());
  }
  
  // 检查消息是否完整
  if (cache->isComplete()) {
    // 重组消息
    std::string fullMessage;
    for (uint16_t i = 0; i < cache->totalFragments; ++i) {
      auto fragmentIt = cache->fragments.find(i);
      if (fragmentIt != cache->fragments.end()) {
        fullMessage.append(*fragmentIt->second);
      }
    }
    
    // 发送给客户端
    conn->send(fullMessage);
    stats_.totalBytesSent.add(fullMessage.size());
    
    // 清理缓存
    context->fragmentCache.erase(fragment.messageId);
  }
}

void MediaProxy::scheduleMessage(const TcpConnectionPtr& conn, const FragmentInfo& fragment) {
  auto context = boost::any_cast<std::shared_ptr<ConnectionContext>>(conn->getContext());
  if (!context) return;
  
  // 文本消息优先
  if (fragment.type == MessageType::TEXT) {
    context->textQueue.push(fragment);
  } else {
    context->mediaQueue.push(fragment);
  }
  
  // 如果当前没有正在发送的消息，立即发送
  if (!conn->outputBuffer()->readableBytes()) {
    sendNextMessage(conn);
  }
}

void MediaProxy::sendNextMessage(const TcpConnectionPtr& conn) {
  auto context = boost::any_cast<std::shared_ptr<ConnectionContext>>(conn->getContext());
  if (!context || conn->outputBuffer()->readableBytes() > 0 || context->isSending) {
    return;
  }
  
  // 优先发送文本消息
  if (!context->textQueue.empty()) {
    FragmentInfo fragment = context->textQueue.front();
    context->textQueue.pop();
    context->isSending = true;
    conn->send(*fragment.data, [context](const TcpConnectionPtr&) {
      context->isSending = false;
    });
    stats_.totalBytesSent.add(fragment.data->size());
  } else if (!context->mediaQueue.empty()) {
    FragmentInfo fragment = context->mediaQueue.front();
    context->mediaQueue.pop();
    context->isSending = true;
    conn->send(*fragment.data, [context](const TcpConnectionPtr&) {
      context->isSending = false;
    });
    stats_.totalBytesSent.add(fragment.data->size());
  } else if (!context->retransmitQueue.empty()) {
    FragmentInfo fragment = context->retransmitQueue.front();
    context->retransmitQueue.pop();
    context->isSending = true;
    conn->send(*fragment.data, [context](const TcpConnectionPtr&) {
      context->isSending = false;
    });
    stats_.totalBytesSent.add(fragment.data->size());
    stats_.totalRetransmissions.increment();
  }
}

void MediaProxy::scheduleMessages(const std::shared_ptr<ConnectionContext>& context) {
  if (!context->isUpstreamConnected || !context->downstreamConn) {
    return;
  }
  
  sendNextMessage(context->downstreamConn);
}

void MediaProxy::scheduleRetransmit(const TcpConnectionPtr& conn, const FragmentInfo& fragment) {
  // 简化实现：实际应该实现基于ACK的重传机制
  // 这里设置一个定时器，在超时后检查是否收到ACK，如果没有则重传
}

void MediaProxy::onRetransmitTimeout(const TcpConnectionPtr& conn, uint32_t messageId, uint16_t fragmentIndex) {
  // 检查是否收到ACK，如果没有则重传
}

void MediaProxy::handleAck(const TcpConnectionPtr& conn, uint32_t messageId, uint16_t fragmentIndex) {
  // 处理ACK，取消对应的重传定时器
}

std::shared_ptr<ConnectionContext> MediaProxy::getContext(const TcpConnectionPtr& conn) {
  MutexLockGuard lock(mutex_);
  auto it = contexts_.find(conn->name());
  if (it != contexts_.end()) {
    return it->second;
  }
  return nullptr;
}

bool MediaProxy::serializeHeader(const MessageHeader& header, std::string& out) {
  out.resize(kHeaderSize);
  char* ptr = const_cast<char*>(out.data());
  
  *reinterpret_cast<uint32_t*>(ptr) = sockets::hostToNetwork32(header.messageId);
  ptr += 4;
  
  *ptr = static_cast<uint8_t>(header.type);
  ptr += 1;
  
  *reinterpret_cast<uint32_t*>(ptr) = sockets::hostToNetwork32(header.totalLength);
  ptr += 4;
  
  *reinterpret_cast<uint16_t*>(ptr) = sockets::hostToNetwork16(header.fragmentIndex);
  ptr += 2;
  
  *reinterpret_cast<uint16_t*>(ptr) = sockets::hostToNetwork16(header.totalFragments);
  ptr += 2;
  
  *reinterpret_cast<uint64_t*>(ptr) = sockets::hostToNetwork64(header.timestamp);
  
  return true;
}

bool MediaProxy::deserializeHeader(const char* data, size_t length, MessageHeader& header) {
  if (length < kHeaderSize) {
    return false;
  }
  
  const char* ptr = data;
  
  header.messageId = sockets::networkToHost32(*reinterpret_cast<const uint32_t*>(ptr));
  ptr += 4;
  
  header.type = static_cast<MessageType>(*ptr);
  ptr += 1;
  
  header.totalLength = sockets::networkToHost32(*reinterpret_cast<const uint32_t*>(ptr));
  ptr += 4;
  
  header.fragmentIndex = sockets::networkToHost16(*reinterpret_cast<const uint16_t*>(ptr));
  ptr += 2;
  
  header.totalFragments = sockets::networkToHost16(*reinterpret_cast<const uint16_t*>(ptr));
  ptr += 2;
  
  header.timestamp = sockets::networkToHost64(*reinterpret_cast<const uint64_t*>(ptr));
  
  return true;
}
