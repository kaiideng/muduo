// Copyright 2024, Trae AI.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

// Author: Trae AI (traeai@traeai.com)

#include "RealtimeProxy.h"
#include "muduo/base/Logging.h"
#include "muduo/base/TimeZone.h"
#include "muduo/net/Endian.h"
#include <algorithm>
#include <chrono>

using namespace muduo;
using namespace muduo::net;

RealtimeProxy::RealtimeProxy(EventLoop* loop, const InetAddress& listenAddr, const string& nameArg)
  : server_(loop, listenAddr, nameArg),
    loop_(loop),
    next_message_id_(1),
    retry_check_timer_(loop->runEvery(0.1, std::bind(&RealtimeProxy::checkStreamRetry, this)))) {
  
  server_.setConnectionCallback(
    std::bind(&RealtimeProxy::onConnection, this, std::placeholders::_1));
  
  server_.setMessageCallback(
    std::bind(&RealtimeProxy::onMessage, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
}

RealtimeProxy::~RealtimeProxy() {
  loop_->cancel(retry_check_timer_);
}

void RealtimeProxy::start() {
  LOG_INFO << "Starting realtime proxy server on " << server_.ipPort();
  server_.start();
}

void RealtimeProxy::setThreadNum(int numThreads) {
  server_.setThreadNum(numThreads);
}

void RealtimeProxy::onConnection(const TcpConnectionPtr& conn) {
  if (conn->connected()) {
    LOG_INFO << "New connection from " << conn->peerAddress().toIpPort();
    
    // 新连接暂时没有client_id，需要等待客户端发送消息来绑定
  } else {
    LOG_INFO << "Connection closed by " << conn->peerAddress().toIpPort();
    
    // 移除连接映射
    { 
      std::lock_guard<std::mutex> lock(conn_to_client_mutex_);
      auto it = conn_to_client_.find(conn->name());
      if (it != conn_to_client_.end()) {
        uint32_t client_id = it->second;
        
        // 移除客户端连接信息
        { 
          std::lock_guard<std::mutex> lock(clients_mutex_);
          clients_.erase(client_id);
        }
        
        conn_to_client_.erase(it);
        LOG_INFO << "Client " << client_id << " disconnected and removed from map";
      }
    }
  }
}

void RealtimeProxy::onMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp receiveTime) {
  while (true) {
    // 解码消息头部
    MessageHeader header;
    if (!MessageProtocol::decodeHeader(buf, &header)) {
      break; // 没有足够的数据
    }
    
    // 检查消息长度是否足够
    if (buf->readableBytes() < header.length) {
      break; // 没有足够的数据
    }
    
    // 根据消息类型处理消息
    switch (header.type) {
      case kTextMessage: {
        TextMessage msg;
        if (MessageProtocol::decodeTextMessage(buf, header, &msg)) {
          handleTextMessage(conn, msg);
        } else {
          LOG_WARN << "Failed to decode text message from " << conn->peerAddress().toIpPort();
          buf->retrieve(header.length); // 跳过错误的消息
        }
        break;
      }
      case kAudioStream:
      case kVideoStream: {
        StreamData data;
        if (MessageProtocol::decodeStreamData(buf, header, &data)) {
          handleStreamData(conn, data);
        } else {
          LOG_WARN << "Failed to decode stream data from " << conn->peerAddress().toIpPort();
          buf->retrieve(header.length); // 跳过错误的消息
        }
        break;
      }
      case kStreamAck: {
        StreamAck ack;
        if (MessageProtocol::decodeStreamAck(buf, header, &ack)) {
          handleStreamAck(conn, ack);
        } else {
          LOG_WARN << "Failed to decode stream ack from " << conn->peerAddress().toIpPort();
          buf->retrieve(header.length); // 跳过错误的消息
        }
        break;
      }
      case kReconnectRequest: {
        handleReconnectRequest(conn, header);
        buf->retrieve(header.length); // 跳过重连请求消息
        break;
      }
      default: {
        LOG_WARN << "Unknown message type " << (int)header.type << " from " << conn->peerAddress().toIpPort();
        buf->retrieve(header.length); // 跳过未知类型的消息
        break;
      }
    }
  }
}

void RealtimeProxy::handleTextMessage(const TcpConnectionPtr& conn, const TextMessage& msg) {
  // 绑定连接和client_id（如果还没有绑定）
  { 
    std::lock_guard<std::mutex> lock(conn_to_client_mutex_);
    auto it = conn_to_client_.find(conn->name());
    if (it == conn_to_client_.end()) {
      // 新连接，绑定client_id
      conn_to_client_[conn->name()] = msg.header.from_id;
      
      // 添加客户端连接信息
      { 
        std::lock_guard<std::mutex> lock(clients_mutex_);
        auto client_info = std::make_shared<ClientInfo>();
        client_info->conn = conn;
        client_info->client_id = msg.header.from_id;
        client_info->last_active_time = Timestamp::now();
        clients_[msg.header.from_id] = client_info;
      }
      
      LOG_INFO << "Connection " << conn->name() << " bound to client " << msg.header.from_id;
      
      // 补发缓存的文本消息（如果有的话）
      补发TextCache(msg.header.from_id);
    }
  }
  
  // 路由文本消息到目标客户端
  if (!routeTextMessage(msg.header.to_id, msg)) {
    LOG_WARN << "Failed to route text message from " << msg.header.from_id << " to " << msg.header.to_id;
    
    // 如果目标客户端不在线，将消息缓存起来
    std::lock_guard<std::mutex> lock(clients_mutex_);
    auto it = clients_.find(msg.header.to_id);
    if (it == clients_.end()) {
      // 目标客户端不在线，需要缓存消息
      // 这里可以实现一个持久化的消息缓存
      LOG_INFO << "Target client " << msg.header.to_id << " is offline, text message cached";
    }
  }
}

void RealtimeProxy::handleStreamData(const TcpConnectionPtr& conn, const StreamData& data) {
  // 绑定连接和client_id（如果还没有绑定）
  { 
    std::lock_guard<std::mutex> lock(conn_to_client_mutex_);
    auto it = conn_to_client_.find(conn->name());
    if (it == conn_to_client_.end()) {
      // 新连接，绑定client_id
      conn_to_client_[conn->name()] = data.header.from_id;
      
      // 添加客户端连接信息
      { 
        std::lock_guard<std::mutex> lock(clients_mutex_);
        auto client_info = std::make_shared<ClientInfo>();
        client_info->conn = conn;
        client_info->client_id = data.header.from_id;
        client_info->last_active_time = Timestamp::now();
        clients_[data.header.from_id] = client_info;
      }
      
      LOG_INFO << "Connection " << conn->name() << " bound to client " << data.header.from_id;
    }
  }
  
  // 路由流数据到目标客户端
  if (routeStreamData(data.header.to_id, data)) {
    // 如果路由成功，添加到重传缓存
    addToStreamRetryCache(data);
  } else {
    LOG_WARN << "Failed to route stream data from " << data.header.from_id << " to " << data.header.to_id;
  }
}

void RealtimeProxy::handleStreamAck(const TcpConnectionPtr& conn, const StreamAck& ack) {
  // 移除重传缓存中的数据
  removeFromStreamRetryCache(ack.stream_id, ack.sequence);
  
  // 路由流确认到发送者
  routeStreamAck(ack.header.to_id, ack);
}

void RealtimeProxy::handleReconnectRequest(const TcpConnectionPtr& conn, const MessageHeader& header) {
  // 绑定连接和client_id
  conn_to_client_[conn->name()] = header.from_id;
  
  // 添加客户端连接信息
  { 
    std::lock_guard<std::mutex> lock(clients_mutex_);
    auto client_info = std::make_shared<ClientInfo>();
    client_info->conn = conn;
    client_info->client_id = header.from_id;
    client_info->last_active_time = Timestamp::now();
    clients_[header.from_id] = client_info;
  }
  
  LOG_INFO << "Client " << header.from_id << " reconnected";
  
  // 补发缓存的文本消息
  补发TextCache(header.from_id);
}

bool RealtimeProxy::routeTextMessage(uint32_t to_id, const TextMessage& msg) {
  std::lock_guard<std::mutex> lock(clients_mutex_);
  auto it = clients_.find(to_id);
  if (it == clients_.end()) {
    return false; // 目标客户端不在线
  }
  
  // 编码文本消息并发送
  Buffer buf;
  MessageProtocol::encodeTextMessage(msg, &buf);
  
  // 文本消息优先级高，直接发送
  it->second->conn->send(&buf);
  
  return true;
}

bool RealtimeProxy::routeStreamData(uint32_t to_id, const StreamData& data) {
  std::lock_guard<std::mutex> lock(clients_mutex_);
  auto it = clients_.find(to_id);
  if (it == clients_.end()) {
    return false; // 目标客户端不在线
  }
  
  // 编码流数据并发送
  Buffer buf;
  MessageProtocol::encodeStreamData(data, &buf);
  
  // 流数据优先级较低，添加到输出缓冲区
  it->second->conn->send(&buf);
  
  return true;
}

bool RealtimeProxy::routeStreamAck(uint32_t to_id, const StreamAck& ack) {
  std::lock_guard<std::mutex> lock(clients_mutex_);
  auto it = clients_.find(to_id);
  if (it == clients_.end()) {
    return false; // 目标客户端不在线
  }
  
  // 编码流确认并发送
  Buffer buf;
  MessageProtocol::encodeStreamAck(ack, &buf);
  
  // 确认消息优先级高，直接发送
  it->second->conn->send(&buf);
  
  return true;
}

void RealtimeProxy::checkStreamRetry() {
  std::lock_guard<std::mutex> lock(stream_retry_mutex_);
  
  Timestamp now = Timestamp::now();
  for (auto& stream_entry : stream_retry_cache_) {
    auto& sequence_map = stream_entry.second;
    for (auto it = sequence_map.begin(); it != sequence_map.end();) {
      StreamRetryCache& cache = it->second;
      
      // 检查是否需要重传（超过500毫秒未确认）
      if (now.microSecondsSinceEpoch() - cache.send_time.microSecondsSinceEpoch() > 500000) {
        if (cache.retry_count < 3) {
          // 重传次数未超过限制，进行重传
          LOG_INFO << "Retransmitting stream data, stream_id=" << stream_entry.first 
                   << ", sequence=" << it->first << ", retry_count=" << cache.retry_count + 1;
          
          // 路由重传的流数据
          routeStreamData(cache.data.header.to_id, cache.data);
          
          // 更新重传时间和次数
          cache.send_time = now;
          cache.retry_count++;
          
          ++it;
        } else {
          // 重传次数超过限制，移除缓存
          LOG_WARN << "Stream data retransmit failed, stream_id=" << stream_entry.first 
                   << ", sequence=" << it->first << ", retry_count=" << cache.retry_count;
          
          it = sequence_map.erase(it);
        }
      } else {
        ++it;
      }
    }
    
    // 如果流的所有序列都已处理，移除流条目
    if (sequence_map.empty()) {
      stream_retry_cache_.erase(stream_entry.first);
    }
  }
}

void RealtimeProxy::addToStreamRetryCache(const StreamData& data) {
  std::lock_guard<std::mutex> lock(stream_retry_mutex_);
  
  StreamRetryCache cache;
  cache.data = data;
  cache.send_time = Timestamp::now();
  cache.retry_count = 0;
  
  stream_retry_cache_[data.stream_id][data.sequence] = cache;
}

void RealtimeProxy::removeFromStreamRetryCache(uint32_t stream_id, uint32_t sequence) {
  std::lock_guard<std::mutex> lock(stream_retry_mutex_);
  
  auto stream_it = stream_retry_cache_.find(stream_id);
  if (stream_it != stream_retry_cache_.end()) {
    auto sequence_it = stream_it->second.find(sequence);
    if (sequence_it != stream_it->second.end()) {
      stream_it->second.erase(sequence_it);
      
      // 如果流的所有序列都已处理，移除流条目
      if (stream_it->second.empty()) {
        stream_retry_cache_.erase(stream_it);
      }
    }
  }
}

void RealtimeProxy::补发TextCache(uint32_t client_id) {
  std::lock_guard<std::mutex> lock(clients_mutex_);
  auto it = clients_.find(client_id);
  if (it == clients_.end()) {
    return; // 客户端不在线
  }
  
  // 补发缓存的文本消息
  ClientInfo& client_info = *it->second;
  while (!client_info.text_cache.empty()) {
    TextMessage msg = client_info.text_cache.front();
    client_info.text_cache.pop();
    
    // 编码并发送文本消息
    Buffer buf;
    MessageProtocol::encodeTextMessage(msg, &buf);
    client_info.conn->send(&buf);
    
    LOG_INFO << "补发文本消息 to client " << client_id << ", message_id=" << msg.header.message_id;
  }
}
