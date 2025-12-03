// Copyright 2024, Trae AI.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

// Author: Trae AI (traeai@traeai.com)

#include "muduo/base/Logging.h"
#include "muduo/base/Thread.h"
#include "muduo/net/EventLoop.h"
#include "muduo/net/TcpClient.h"
#include "muduo/net/InetAddress.h"
#include "MessageProtocol.h"
#include <vector>
#include <atomic>
#include <chrono>
#include <random>

using namespace muduo;
using namespace muduo::net;

class PerformanceTest {
public:
  PerformanceTest(const std::string& server_ip, uint16_t server_port, int client_count)
    : server_ip_(server_ip),
      server_port_(server_port),
      client_count_(client_count),
      total_text_messages_sent_(0),
      total_text_messages_received_(0),
      total_stream_packets_sent_(0),
      total_stream_packets_received_(0),
      total_stream_retransmits_(0) {
    
    // 初始化随机数生成器
    std::random_device rd;
    random_gen_.seed(rd());
  }
  
  // 启动性能测试
  void start() {
    LOG_INFO << "Starting performance test with " << client_count_ << " clients";
    
    // 创建事件循环线程
    event_loop_thread_ = std::thread(&PerformanceTest::eventLoopThreadFunc, this);
    
    // 等待事件循环初始化完成
    { 
      std::unique_lock<std::mutex> lock(mutex_);
      cond_var_.wait(lock, [this]() { return event_loop_ != nullptr; });
    }
    
    // 创建多个客户端
    for (int i = 0; i < client_count_; ++i) {
      createClient(i);
    }
    
    // 启动测试数据发送
    event_loop_->runAfter(1.0, std::bind(&PerformanceTest::startDataSend, this));
    
    // 定期打印测试结果
    event_loop_->runEvery(5.0, std::bind(&PerformanceTest::printTestResults, this));
  }
  
  // 停止性能测试
  void stop() {
    LOG_INFO << "Stopping performance test";
    
    // 停止事件循环
    event_loop_->quit();
    
    // 等待事件循环线程结束
    if (event_loop_thread_.joinable()) {
      event_loop_thread_.join();
    }
    
    // 打印最终测试结果
    printTestResults();
  }
  
private:
  // 事件循环线程函数
  void eventLoopThreadFunc() {
    EventLoop loop;
    
    { 
      std::lock_guard<std::mutex> lock(mutex_);
      event_loop_ = &loop;
      cond_var_.notify_one();
    }
    
    loop.loop();
    
    { 
      std::lock_guard<std::mutex> lock(mutex_);
      event_loop_ = nullptr;
    }
  }
  
  // 创建客户端
  void createClient(int client_id) {
    InetAddress server_addr(server_ip_, server_port_);
    
    auto client = std::make_shared<TcpClient>(event_loop_, server_addr, "PerformanceTestClient-" + std::to_string(client_id));
    
    client->setConnectionCallback(
      std::bind(&PerformanceTest::onConnection, this, std::placeholders::_1, client_id));
    
    client->setMessageCallback(
      std::bind(&PerformanceTest::onMessage, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3, client_id));
    
    client->connect();
    
    clients_.push_back(client);
  }
  
  // 连接回调
  void onConnection(const TcpConnectionPtr& conn, int client_id) {
    if (conn->connected()) {
      LOG_INFO << "Client " << client_id << " connected to server";
      
      // 发送重连请求（绑定client_id）
      MessageHeader header;
      header.length = sizeof(MessageHeader);
      header.message_id = 0;
      header.type = kReconnectRequest;
      header.priority = 0;
      header.timestamp = static_cast<uint32_t>(std::chrono::system_clock::to_time_t(std::chrono::system_clock::now()));
      header.from_id = static_cast<uint32_t>(client_id);
      header.to_id = 0;
      
      Buffer buf;
      buf.append(&header, sizeof(MessageHeader));
      conn->send(&buf);
    } else {
      LOG_INFO << "Client " << client_id << " disconnected from server";
    }
  }
  
  // 消息回调
  void onMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp receiveTime, int client_id) {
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
            // 处理接收到的文本消息
            handleTextMessageReceived(msg, receiveTime);
          } else {
            LOG_WARN << "Client " << client_id << " failed to decode text message";
            buf->retrieve(header.length); // 跳过错误的消息
          }
          break;
        }
        case kAudioStream:
        case kVideoStream: {
          StreamData data;
          if (MessageProtocol::decodeStreamData(buf, header, &data)) {
            // 处理接收到的流数据
            handleStreamDataReceived(data, receiveTime);
            
            // 发送流确认
            sendStreamAck(conn, data);
          } else {
            LOG_WARN << "Client " << client_id << " failed to decode stream data";
            buf->retrieve(header.length); // 跳过错误的消息
          }
          break;
        }
        case kStreamAck: {
          StreamAck ack;
          if (MessageProtocol::decodeStreamAck(buf, header, &ack)) {
            // 处理接收到的流确认
            handleStreamAckReceived(ack);
          } else {
            LOG_WARN << "Client " << client_id << " failed to decode stream ack";
            buf->retrieve(header.length); // 跳过错误的消息
          }
          break;
        }
        default: {
          LOG_WARN << "Client " << client_id << " received unknown message type " << (int)header.type;
          buf->retrieve(header.length); // 跳过未知类型的消息
          break;
        }
      }
    }
  }
  
  // 处理接收到的文本消息
  void handleTextMessageReceived(const TextMessage& msg, Timestamp receiveTime) {
    total_text_messages_received_++;
    
    // 计算文本消息延迟
    int64_t delay_ms = (receiveTime.microSecondsSinceEpoch() / 1000) - msg.header.timestamp;
    
    // 记录延迟统计
    std::lock_guard<std::mutex> lock(text_delay_mutex_);
    text_message_delays_.push_back(delay_ms);
  }
  
  // 处理接收到的流数据
  void handleStreamDataReceived(const StreamData& data, Timestamp receiveTime) {
    total_stream_packets_received_++;
    
    // 计算流延迟
    int64_t delay_ms = (receiveTime.microSecondsSinceEpoch() / 1000) - data.header.timestamp;
    
    // 记录延迟统计
    std::lock_guard<std::mutex> lock(stream_delay_mutex_);
    stream_delays_.push_back(delay_ms);
  }
  
  // 处理接收到的流确认
  void handleStreamAckReceived(const StreamAck& ack) {
    // 这里可以处理流确认，例如更新重传统计
  }
  
  // 发送流确认
  void sendStreamAck(const TcpConnectionPtr& conn, const StreamData& data) {
    StreamAck ack;
    ack.header.length = sizeof(MessageHeader) + sizeof(uint32_t) + sizeof(uint32_t) + sizeof(bool);
    ack.header.message_id = 0;
    ack.header.type = kStreamAck;
    ack.header.priority = 0;
    ack.header.timestamp = static_cast<uint32_t>(std::chrono::system_clock::to_time_t(std::chrono::system_clock::now()));
    ack.header.from_id = data.header.to_id;
    ack.header.to_id = data.header.from_id;
    ack.stream_id = data.stream_id;
    ack.sequence = data.sequence;
    ack.is_success = true;
    
    Buffer buf;
    MessageProtocol::encodeStreamAck(ack, &buf);
    conn->send(&buf);
  }
  
  // 开始数据发送
  void startDataSend() {
    LOG_INFO << "Starting data send";
    
    // 启动文本消息发送
    for (int i = 0; i < clients_.size(); ++i) {
      if (clients_[i]->connection()) {
        event_loop_->runEvery(0.01, std::bind(&PerformanceTest::sendTextMessage, this, i));
      }
    }
    
    // 启动流数据发送
    for (int i = 0; i < clients_.size(); ++i) {
      if (clients_[i]->connection()) {
        event_loop_->runEvery(0.005, std::bind(&PerformanceTest::sendStreamData, this, i));
      }
    }
  }
  
  // 发送文本消息
  void sendTextMessage(int client_id) {
    auto conn = clients_[client_id]->connection();
    if (!conn || !conn->connected()) {
      return;
    }
    
    // 创建文本消息
    TextMessage msg;
    msg.header.length = sizeof(MessageHeader) + 100; // 100字节的文本内容
    msg.header.message_id = static_cast<uint16_t>(next_message_id_++);
    msg.header.type = kTextMessage;
    msg.header.priority = 0; // 最高优先级
    msg.header.timestamp = static_cast<uint32_t>(std::chrono::system_clock::to_time_t(std::chrono::system_clock::now()));
    msg.header.from_id = static_cast<uint32_t>(client_id);
    msg.header.to_id = static_cast<uint32_t>((client_id + 1) % client_count_); // 发送给下一个客户端
    msg.content = std::string(100, 'A'); // 100字节的文本内容
    
    // 编码并发送文本消息
    Buffer buf;
    MessageProtocol::encodeTextMessage(msg, &buf);
    conn->send(&buf);
    
    total_text_messages_sent_++;
  }
  
  // 发送流数据
  void sendStreamData(int client_id) {
    auto conn = clients_[client_id]->connection();
    if (!conn || !conn->connected()) {
      return;
    }
    
    // 创建流数据
    StreamData data;
    data.header.length = sizeof(MessageHeader) + sizeof(uint32_t) + sizeof(uint32_t) + sizeof(bool) + 512; // 512字节的流数据
    data.header.message_id = static_cast<uint16_t>(next_message_id_++);
    data.header.type = kVideoStream; // 视频流类型
    data.header.priority = 10; // 较低优先级
    data.header.timestamp = static_cast<uint32_t>(std::chrono::system_clock::to_time_t(std::chrono::system_clock::now()));
    data.header.from_id = static_cast<uint32_t>(client_id);
    data.header.to_id = static_cast<uint32_t>((client_id + 1) % client_count_); // 发送给下一个客户端
    data.stream_id = static_cast<uint32_t>(client_id);
    data.sequence = static_cast<uint32_t>(next_stream_sequence_[client_id]++);
    data.is_last = false;
    data.data = std::string(512, 'B'); // 512字节的流数据
    
    // 编码并发送流数据
    Buffer buf;
    MessageProtocol::encodeStreamData(data, &buf);
    conn->send(&buf);
    
    total_stream_packets_sent_++;
  }
  
  // 打印测试结果
  void printTestResults() {
    LOG_INFO << "Performance Test Results:";
    LOG_INFO << "Total text messages sent: " << total_text_messages_sent_;
    LOG_INFO << "Total text messages received: " << total_text_messages_received_;
    LOG_INFO << "Text message success rate: " << (total_text_messages_sent_ > 0 ? (static_cast<double>(total_text_messages_received_) / total_text_messages_sent_) * 100 : 0) << "%";
    
    // 计算文本消息延迟统计
    if (!text_message_delays_.empty()) {
      std::lock_guard<std::mutex> lock(text_delay_mutex_);
      
      double avg_delay = 0;
      int64_t min_delay = text_message_delays_[0];
      int64_t max_delay = text_message_delays_[0];
      
      for (int64_t delay : text_message_delays_) {
        avg_delay += delay;
        if (delay < min_delay) {
          min_delay = delay;
        }
        if (delay > max_delay) {
          max_delay = delay;
        }
      }
      
      avg_delay /= text_message_delays_.size();
      
      LOG_INFO << "Text message delay - Average: " << avg_delay << " ms, Min: " << min_delay << " ms, Max: " << max_delay << " ms";
    }
    
    LOG_INFO << "Total stream packets sent: " << total_stream_packets_sent_;
    LOG_INFO << "Total stream packets received: " << total_stream_packets_received_;
    LOG_INFO << "Stream packet success rate: " << (total_stream_packets_sent_ > 0 ? (static_cast<double>(total_stream_packets_received_) / total_stream_packets_sent_) * 100 : 0) << "%";
    
    // 计算流延迟统计
    if (!stream_delays_.empty()) {
      std::lock_guard<std::mutex> lock(stream_delay_mutex_);
      
      double avg_delay = 0;
      int64_t min_delay = stream_delays_[0];
      int64_t max_delay = stream_delays_[0];
      
      for (int64_t delay : stream_delays_) {
        avg_delay += delay;
        if (delay < min_delay) {
          min_delay = delay;
        }
        if (delay > max_delay) {
          max_delay = delay;
        }
      }
      
      avg_delay /= stream_delays_.size();
      
      LOG_INFO << "Stream delay - Average: " << avg_delay << " ms, Min: " << min_delay << " ms, Max: " << max_delay << " ms";
    }
    
    LOG_INFO << "Total stream retransmits: " << total_stream_retransmits_;
  }
  
  std::string server_ip_;
  uint16_t server_port_;
  int client_count_;
  
  std::thread event_loop_thread_;
  EventLoop* event_loop_ = nullptr;
  mutable std::mutex mutex_;
  std::condition_variable cond_var_;
  
  std::vector<std::shared_ptr<TcpClient>> clients_;
  
  std::atomic<int> next_message_id_ = {1};
  std::vector<int> next_stream_sequence_;
  
  std::atomic<int64_t> total_text_messages_sent_;
  std::atomic<int64_t> total_text_messages_received_;
  std::vector<int64_t> text_message_delays_;
  mutable std::mutex text_delay_mutex_;
  
  std::atomic<int64_t> total_stream_packets_sent_;
  std::atomic<int64_t> total_stream_packets_received_;
  std::vector<int64_t> stream_delays_;
  mutable std::mutex stream_delay_mutex_;
  
  std::atomic<int64_t> total_stream_retransmits_;
  
  std::mt19937 random_gen_;
};

int main(int argc, char* argv[]) {
  // 初始化日志
  Logger::setLogLevel(Logger::INFO);
  
  // 解析命令行参数
  std::string server_ip = "127.0.0.1";
  uint16_t server_port = 8888;
  int client_count = 100;
  
  if (argc >= 2) {
    server_ip = argv[1];
  }
  
  if (argc >= 3) {
    server_port = static_cast<uint16_t>(std::stoi(argv[2]));
  }
  
  if (argc >= 4) {
    client_count = std::stoi(argv[3]);
  }
  
  LOG_INFO << "Performance test client starting";
  LOG_INFO << "Server IP: " << server_ip;
  LOG_INFO << "Server port: " << server_port;
  LOG_INFO << "Client count: " << client_count;
  
  // 创建性能测试对象
  PerformanceTest test(server_ip, server_port, client_count);
  
  // 启动性能测试
  test.start();
  
  // 运行测试1分钟
  std::this_thread::sleep_for(std::chrono::minutes(1));
  
  // 停止性能测试
  test.stop();
  
  return 0;
}
