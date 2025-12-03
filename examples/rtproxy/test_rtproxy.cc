#include "examples/rtproxy/RtProxyServer.h"
#include "examples/rtproxy/MessageCodec.h"
#include "muduo/base/Logging.h"
#include "muduo/net/EventLoop.h"
#include "muduo/net/TcpClient.h"
#include "muduo/net/InetAddress.h"
#include <iostream>
#include <string>
#include <vector>
#include <thread>
#include <chrono>

using namespace muduo;
using namespace muduo::net;

// 测试客户端类
class TestClient {
public:
  TestClient(EventLoop* loop, const InetAddress& serverAddr, uint32_t clientId)
    : loop_(loop),
      client_(loop, serverAddr, "TestClient"),
      clientId_(clientId),
      sequence_(0) {
    client_.setConnectionCallback(
        std::bind(&TestClient::onConnection, this, _1));
    client_.setMessageCallback(
        std::bind(&TestClient::onMessage, this, _1, _2, _3));
  }

  void connect() {
    client_.connect();
  }

  void disconnect() {
    client_.disconnect();
  }

  void sendAudioPacket(const std::string& data) {
    if (connected_) {
      MessageCodec::AudioPacket packet;
      packet.header.type = static_cast<uint16_t>(MessageType::kAudio);
      packet.header.version = 1;
      packet.header.sequence = sequence_++;
      packet.header.timestamp = Timestamp::now().microSecondsSinceEpoch();
      packet.header.sourceId = clientId_;
      packet.header.destinationId = 0; // 广播
      packet.data = data;
      
      std::string encoded = MessageCodec::encode(packet);
      client_.connection()->send(encoded.data(), encoded.size());
    }
  }

  void sendVideoPacket(const std::string& data) {
    if (connected_) {
      MessageCodec::VideoPacket packet;
      packet.header.type = static_cast<uint16_t>(MessageType::kVideo);
      packet.header.version = 1;
      packet.header.sequence = sequence_++;
      packet.header.timestamp = Timestamp::now().microSecondsSinceEpoch();
      packet.header.sourceId = clientId_;
      packet.header.destinationId = 0; // 广播
      packet.data = data;
      
      std::string encoded = MessageCodec::encode(packet);
      client_.connection()->send(encoded.data(), encoded.size());
    }
  }

  void sendTextMessage(const std::string& text) {
    if (connected_) {
      MessageCodec::TextMessage message;
      message.header.type = static_cast<uint16_t>(MessageType::kText);
      message.header.version = 1;
      message.header.sequence = sequence_++;
      message.header.timestamp = Timestamp::now().microSecondsSinceEpoch();
      message.header.sourceId = clientId_;
      message.header.destinationId = 0; // 广播
      message.text = text;
      
      std::string encoded = MessageCodec::encode(message);
      client_.connection()->send(encoded.data(), encoded.size());
    }
  }

  void sendControlMessage(const std::string& command, const std::string& data) {
    if (connected_) {
      MessageCodec::ControlMessage message;
      message.header.type = static_cast<uint16_t>(MessageType::kControl);
      message.header.version = 1;
      message.header.sequence = sequence_++;
      message.header.timestamp = Timestamp::now().microSecondsSinceEpoch();
      message.header.sourceId = clientId_;
      message.header.destinationId = 0; // 广播
      message.command = command;
      message.data = data;
      
      std::string encoded = MessageCodec::encode(message);
      client_.connection()->send(encoded.data(), encoded.size());
    }
  }

  void sendRetransmitRequest(MessageType type, uint32_t fromSequence, uint32_t toSequence) {
    if (connected_) {
      MessageCodec::RetransmitRequest request;
      request.header.type = static_cast<uint16_t>(MessageType::kRetransmit);
      request.header.version = 1;
      request.header.sequence = sequence_++;
      request.header.timestamp = Timestamp::now().microSecondsSinceEpoch();
      request.header.sourceId = clientId_;
      request.header.destinationId = 0; // 广播
      request.streamType = static_cast<uint16_t>(type);
      request.fromSequence = fromSequence;
      request.toSequence = toSequence;
      
      std::string encoded = MessageCodec::encode(request);
      client_.connection()->send(encoded.data(), encoded.size());
    }
  }

private:
  void onConnection(const TcpConnectionPtr& conn) {
    LOG_INFO << "TestClient " << clientId_ << " connection " << conn->peerAddress().toIpPort() 
             << (conn->connected() ? " up" : " down");
    
    if (conn->connected()) {
      connected_ = true;
      connection_ = conn;
      
      // 发送心跳消息
      sendControlMessage("heartbeat", "");
    } else {
      connected_ = false;
      connection_.reset();
    }
  }

  void onMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp receiveTime) {
    while (buf->readableBytes() >= sizeof(MessageCodec::MessageHeader)) {
      const MessageCodec::MessageHeader* header = 
          reinterpret_cast<const MessageCodec::MessageHeader*>(buf->peek());
      
      if (buf->readableBytes() < header->length) {
        break; // 消息不完整，等待更多数据
      }
      
      // 解码消息
      std::string messageData(buf->peek(), header->length);
      auto decoded = MessageCodec::decode(messageData);
      
      if (decoded) {
        // 处理不同类型的消息
        switch (static_cast<MessageType>(header->type)) {
          case MessageType::kAudio:
            handleAudioPacket(std::get<MessageCodec::AudioPacket>(*decoded));
            break;
          case MessageType::kVideo:
            handleVideoPacket(std::get<MessageCodec::VideoPacket>(*decoded));
            break;
          case MessageType::kText:
            handleTextMessage(std::get<MessageCodec::TextMessage>(*decoded));
            break;
          case MessageType::kControl:
            handleControlMessage(std::get<MessageCodec::ControlMessage>(*decoded));
            break;
          case MessageType::kRetransmit:
            handleRetransmitRequest(std::get<MessageCodec::RetransmitRequest>(*decoded));
            break;
          case MessageType::kRetransmitAck:
            handleRetransmitAck(std::get<MessageCodec::RetransmitAck>(*decoded));
            break;
          default:
            LOG_WARN << "Unknown message type: " << header->type;
            break;
        }
      }
      
      // 移除已处理的消息
      buf->retrieve(header->length);
    }
  }

  void handleAudioPacket(const MessageCodec::AudioPacket& packet) {
    LOG_INFO << "TestClient " << clientId_ << " received audio packet from " 
             << packet.header.sourceId << ", sequence: " << packet.header.sequence 
             << ", data size: " << packet.data.size();
  }

  void handleVideoPacket(const MessageCodec::VideoPacket& packet) {
    LOG_INFO << "TestClient " << clientId_ << " received video packet from " 
             << packet.header.sourceId << ", sequence: " << packet.header.sequence 
             << ", data size: " << packet.data.size();
  }

  void handleTextMessage(const MessageCodec::TextMessage& message) {
    LOG_INFO << "TestClient " << clientId_ << " received text message from " 
             << message.header.sourceId << ": " << message.text;
  }

  void handleControlMessage(const MessageCodec::ControlMessage& message) {
    LOG_INFO << "TestClient " << clientId_ << " received control message from " 
             << message.header.sourceId << ", command: " << message.command 
             << ", data: " << message.data;
  }

  void handleRetransmitRequest(const MessageCodec::RetransmitRequest& request) {
    LOG_INFO << "TestClient " << clientId_ << " received retransmit request from " 
             << request.header.sourceId << ", stream type: " << request.streamType 
             << ", from: " << request.fromSequence << ", to: " << request.toSequence;
  }

  void handleRetransmitAck(const MessageCodec::RetransmitAck& ack) {
    LOG_INFO << "TestClient " << clientId_ << " received retransmit ack from " 
             << ack.header.sourceId << ", stream type: " << ack.streamType 
             << ", sequence: " << ack.sequence << ", data size: " << ack.data.size();
  }

private:
  EventLoop* loop_;
  TcpClient client_;
  uint32_t clientId_;
  uint32_t sequence_;
  bool connected_ = false;
  TcpConnectionPtr connection_;
};

// 测试函数
void testSingleClient() {
  LOG_INFO << "Starting single client test...";
  
  EventLoop loop;
  InetAddress serverAddr("127.0.0.1", 8888);
  TestClient client(&loop, serverAddr, 1);
  
  client.connect();
  
  // 发送测试数据
  loop.runAfter(1.0, [&client]() {
    client.sendTextMessage("Hello, world!");
  });
  
  loop.runAfter(2.0, [&client]() {
    client.sendAudioPacket(std::string(1024, 'A')); // 1KB音频数据
  });
  
  loop.runAfter(3.0, [&client]() {
    client.sendVideoPacket(std::string(4096, 'V')); // 4KB视频数据
  });
  
  loop.runAfter(4.0, [&client]() {
    client.disconnect();
  });
  
  loop.runAfter(5.0, [&loop]() {
    loop.quit();
  });
  
  loop.loop();
  
  LOG_INFO << "Single client test completed.";
}

void testMultipleClients(int clientCount) {
  LOG_INFO << "Starting multiple clients test with " << clientCount << " clients...";
  
  EventLoop loop;
  InetAddress serverAddr("127.0.0.1", 8888);
  std::vector<std::unique_ptr<TestClient>> clients;
  
  // 创建多个客户端
  for (int i = 0; i < clientCount; ++i) {
    clients.emplace_back(new TestClient(&loop, serverAddr, i + 1));
    clients.back()->connect();
  }
  
  // 每个客户端发送测试数据
  for (int i = 0; i < clientCount; ++i) {
    loop.runAfter(1.0 + i * 0.1, [&clients, i]() {
      clients[i]->sendTextMessage("Hello from client " + std::to_string(i + 1));
    });
    
    loop.runAfter(2.0 + i * 0.1, [&clients, i]() {
      clients[i]->sendAudioPacket(std::string(512, 'A' + i % 26));
    });
  }
  
  // 断开连接
  loop.runAfter(5.0, [&clients]() {
    for (auto& client : clients) {
      client->disconnect();
    }
  });
  
  loop.runAfter(6.0, [&loop]() {
    loop.quit();
  });
  
  loop.loop();
  
  LOG_INFO << "Multiple clients test completed.";
}

void testMessagePriority() {
  LOG_INFO << "Starting message priority test...";
  
  EventLoop loop;
  InetAddress serverAddr("127.0.0.1", 8888);
  TestClient client(&loop, serverAddr, 1);
  
  client.connect();
  
  // 发送大量音视频数据
  loop.runAfter(1.0, [&client]() {
    for (int i = 0; i < 100; ++i) {
      client.sendAudioPacket(std::string(1024, 'A'));
      client.sendVideoPacket(std::string(4096, 'V'));
    }
  });
  
  // 在音视频数据发送过程中发送文本消息
  loop.runAfter(1.5, [&client]() {
    client.sendTextMessage("High priority text message - should be delivered quickly");
  });
  
  loop.runAfter(3.0, [&client]() {
    client.disconnect();
  });
  
  loop.runAfter(4.0, [&loop]() {
    loop.quit();
  });
  
  loop.loop();
  
  LOG_INFO << "Message priority test completed.";
}

int main(int argc, char* argv[]) {
  // 初始化日志系统
  Logger::setLogLevel(Logger::INFO);
  
  if (argc < 2) {
    std::cout << "Usage: test_rtproxy <test_type> [params]\n";
    std::cout << "Test types:\n";
    std::cout << "  single        - Single client test\n";
    std::cout << "  multiple <n>  - Multiple clients test with n clients\n";
    std::cout << "  priority      - Message priority test\n";
    return 1;
  }
  
  std::string testType = argv[1];
  
  if (testType == "single") {
    testSingleClient();
  } else if (testType == "multiple" && argc == 3) {
    int clientCount = atoi(argv[2]);
    testMultipleClients(clientCount);
  } else if (testType == "priority") {
    testMessagePriority();
  } else {
    std::cout << "Invalid test type or parameters\n";
    return 1;
  }
  
  return 0;
}
