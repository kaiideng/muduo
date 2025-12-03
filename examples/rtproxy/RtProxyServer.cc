#include "examples/rtproxy/RtProxyServer.h"
#include "examples/rtproxy/MessageCodec.h"
#include "examples/rtproxy/ConnectionManager.h"
#include "muduo/base/Logging.h"
#include "muduo/base/Mutex.h"
#include "muduo/net/EventLoop.h"
#include "muduo/net/TcpConnection.h"
#include "muduo/net/Buffer.h"
#include "muduo/net/InetAddress.h"

using namespace muduo;
using namespace muduo::net;

RtProxyServer::RtProxyServer(EventLoop* loop, const InetAddress& listenAddr, int threadNum)
  : loop_(loop),
    server_(loop, listenAddr, "RtProxyServer"),
    stats_()
{
  server_.setConnectionCallback(
      std::bind(&RtProxyServer::onConnection, this, _1));
  server_.setMessageCallback(
      std::bind(&RtProxyServer::onMessage, this, _1, _2, _3));
  server_.setThreadNum(threadNum);
}

RtProxyServer::~RtProxyServer() {
}

void RtProxyServer::start() {
  LOG_INFO << "Starting RtProxyServer on " << server_.ipPort();
  server_.start();
}

void RtProxyServer::onConnection(const TcpConnectionPtr& conn) {
  LOG_INFO << "RtProxyServer - " << conn->peerAddress().toIpPort() << " -> "
           << conn->localAddress().toIpPort() << " is "
           << (conn->connected() ? "UP" : "DOWN");

  if (conn->connected()) {
    stats_.totalConnections.increment();
    stats_.activeConnections.increment();
    
    MutexLockGuard lock(connectionsMutex_);
    connections_[conn->name()] = conn;
    
    // 设置连接上下文，用于存储连接类型和状态
    conn->setContext(ConnectionState());
  } else {
    stats_.activeConnections.decrement();
    
    MutexLockGuard lock(connectionsMutex_);
    connections_.erase(conn->name());
    
    MutexLockGuard clientLock(clientServerMutex_);
    // 清理客户端-服务器映射
    for (auto it = clientServerMap_.begin(); it != clientServerMap_.end();) {
      if (it->second == conn->name()) {
        it = clientServerMap_.erase(it);
      } else {
        ++it;
      }
    }
  }
}

void RtProxyServer::onMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp receiveTime) {
  MessageCodec codec;
  Message msg;
  
  while (codec.decode(buf, &msg)) {
    // 处理消息
    switch (msg.type) {
      case MessageType::kAudio:
        stats_.totalAudioPackets.increment();
        // 处理音频包
        handleAudioPacket(conn, msg, receiveTime);
        break;
      case MessageType::kVideo:
        stats_.totalVideoPackets.increment();
        // 处理视频包
        handleVideoPacket(conn, msg, receiveTime);
        break;
      case MessageType::kText:
        stats_.totalTextMessages.increment();
        // 处理文本消息
        handleTextMessage(conn, msg, receiveTime);
        break;
      case MessageType::kControl:
        // 处理控制消息
        handleControlMessage(conn, msg);
        break;
      default:
        LOG_WARN << "Unknown message type: " << static_cast<int>(msg.type);
        stats_.droppedPackets.increment();
        break;
    }
  }
}

void RtProxyServer::handleAudioPacket(const TcpConnectionPtr& conn, const Message& msg, Timestamp receiveTime) {
  // 音视频包处理逻辑：直接转发，优先级低于文本消息
  forwardPacket(conn, msg);
}

void RtProxyServer::handleVideoPacket(const TcpConnectionPtr& conn, const Message& msg, Timestamp receiveTime) {
  // 音视频包处理逻辑：直接转发，优先级低于文本消息
  forwardPacket(conn, msg);
}

void RtProxyServer::handleTextMessage(const TcpConnectionPtr& conn, const Message& msg, Timestamp receiveTime) {
  // 文本消息处理逻辑：优先转发
  forwardPacket(conn, msg, true);
  
  // 计算文本消息延迟
  if (msg.timestamp > 0) {
    int64_t delay = receiveTime.microSecondsSinceEpoch() - msg.timestamp;
    stats_.textMessageDelay.add(delay);
  }
}

void RtProxyServer::handleControlMessage(const TcpConnectionPtr& conn, const Message& msg) {
  // 处理控制消息，如客户端注册、服务器注册、心跳等
  const ControlMessage& controlMsg = boost::any_cast<const ControlMessage&>(msg.payload);
  
  switch (controlMsg.type) {
    case ControlType::kClientRegister:
      // 客户端注册：记录客户端ID和连接
      { 
        MutexLockGuard lock(clientServerMutex_);
        clientServerMap_[controlMsg.clientId] = conn->name();
        LOG_INFO << "Client registered: " << controlMsg.clientId << " -> " << conn->name();
      }
      break;
    case ControlType::kServerRegister:
      // 服务器注册：记录服务器ID和连接
      conn->setContext(ConnectionState(ConnectionType::kServer, controlMsg.serverId));
      LOG_INFO << "Server registered: " << controlMsg.serverId << " -> " << conn->name();
      break;
    case ControlType::kHeartbeat:
      // 心跳消息：更新连接最后活跃时间
      { 
        ConnectionState* state = boost::any_cast<ConnectionState>(conn->getMutableContext());
        if (state) {
          state->lastHeartbeat = Timestamp::now();
        }
      }
      break;
    default:
      LOG_WARN << "Unknown control message type: " << static_cast<int>(controlMsg.type);
      break;
  }
}

void RtProxyServer::forwardPacket(const TcpConnectionPtr& conn, const Message& msg, bool highPriority) {
  // 转发逻辑：根据消息中的目标ID找到对应的连接并转发
  std::string targetId = msg.targetId;
  TcpConnectionPtr targetConn;
  
  { 
    MutexLockGuard lock(clientServerMutex_);
    auto it = clientServerMap_.find(targetId);
    if (it != clientServerMap_.end()) {
      MutexLockGuard connLock(connectionsMutex_);
      auto connIt = connections_.find(it->second);
      if (connIt != connections_.end()) {
        targetConn = connIt->second;
      }
    }
  }
  
  if (targetConn && targetConn->connected()) {
    // 编码并发送消息
    Buffer buf;
    MessageCodec codec;
    codec.encode(&buf, msg);
    
    if (highPriority) {
      // 高优先级消息：插入到输出缓冲区前面
      targetConn->outputBuffer()->prepend(buf.peek(), buf.readableBytes());
      targetConn->getLoop()->queueInLoop(std::bind(&TcpConnection::sendInLoop, targetConn, StringPiece("", 0)));
    } else {
      // 普通优先级消息：追加到输出缓冲区
      targetConn->send(&buf);
    }
  } else {
    LOG_WARN << "Target connection not found or disconnected: " << targetId;
    stats_.droppedPackets.increment();
  }
}

void RtProxyServer::removeConnection(const TcpConnectionPtr& conn) {
  loop_->runInLoop(std::bind(&RtProxyServer::removeConnectionInLoop, this, conn));
}
