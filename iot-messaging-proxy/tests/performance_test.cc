#include "muduo/net/TcpClient.h"
#include "muduo/base/Logging.h"
#include "muduo/base/Thread.h"
#include "muduo/net/EventLoop.h"
#include "muduo/net/InetAddress.h"
#include <iostream>
#include <string>
#include <vector>
#include <thread>
#include <chrono>
#include <atomic>
#include <mutex>
#include <algorithm>

using namespace muduo;
using namespace muduo::net;

// 消息头结构
struct MessageHeader {
    uint8_t version;       // 版本号
    uint8_t priority;      // 优先级
    uint8_t terminalType;  // 终端类型
    char sourceId[16];     // 源终端ID
    char targetId[16];     // 目标终端ID
    uint32_t bodyLength;   // 消息体长度
};

// 终端类型枚举
enum TerminalType {
    VEHICLE = 0x01,
    ROADSIDE = 0x02,
    CLOUD = 0x03
};

// 消息优先级枚举
enum MessagePriority {
    EMERGENCY = 0x01,
    HIGH = 0x02,
    MEDIUM = 0x03,
    LOW = 0x04
};

// 测试统计信息
struct TestStats {
    std::atomic<uint64_t> totalConnections{0};
    std::atomic<uint64_t> successfulConnections{0};
    std::atomic<uint64_t> failedConnections{0};
    std::atomic<uint64_t> totalMessagesSent{0};
    std::atomic<uint64_t> totalMessagesReceived{0};
    std::atomic<uint64_t> emergencyMessagesSent{0};
    std::atomic<uint64_t> averageLatency{0};
    std::vector<uint64_t> latencySamples;
    std::mutex latencyMutex;
};

class PerformanceClient {
public:
    PerformanceClient(EventLoop* loop, const InetAddress& serverAddr, 
                     const std::string& clientId, TestStats* stats)
        : client_(loop, serverAddr, "PerformanceClient"),
          loop_(loop),
          clientId_(clientId),
          stats_(stats),
          connected_(false) {
        
        client_.setConnectionCallback(
            std::bind(&PerformanceClient::onConnection, this, _1));
        client_.setMessageCallback(
            std::bind(&PerformanceClient::onMessage, this, _1, _2, _3));
        
        // 设置不重试连接，由测试框架控制
        client_.enableRetry(false);
    }

    void connect() {
        stats_->totalConnections++;
        client_.connect();
    }

    void disconnect() {
        if (connected_) {
            client_.disconnect();
            connected_ = false;
        }
    }

    bool isConnected() const {
        return connected_;
    }

    void sendMessage(MessagePriority priority, const std::string& content, uint64_t sendTime = 0) {
        if (connected_ && connection_) {
            MessageHeader header;
            memset(&header, 0, sizeof(header));
            
            header.version = 0x01;
            header.priority = priority;
            header.terminalType = VEHICLE;
            strncpy(header.sourceId, clientId_.c_str(), sizeof(header.sourceId) - 1);
            strncpy(header.targetId, "CLOUD_SERVER", sizeof(header.targetId) - 1);
            header.bodyLength = static_cast<uint32_t>(content.size());
            
            Buffer buf;
            buf.append(reinterpret_cast<const char*>(&header), sizeof(header));
            buf.append(content);
            
            // 如果是紧急消息，记录发送时间用于延迟统计
            if (priority == EMERGENCY && sendTime > 0) {
                { 
                    std::lock_guard<std::mutex> lock(sendTimeMutex_);
                    sendTimes_.push_back(sendTime);
                }
                stats_->emergencyMessagesSent++;
            }
            
            connection_->send(&buf);
            stats_->totalMessagesSent++;
        }
    }

    void sendTestMessage(MessagePriority priority = MEDIUM) {
        char msg[100];
        snprintf(msg, sizeof(msg),
                 "{\"id\":\"%s\",\"test\":\"performance\",\"timestamp\":%lld}",
                 clientId_.c_str(),
                 static_cast<long long>(Timestamp::now().microSecondsSinceEpoch()));
        
        if (priority == EMERGENCY) {
            sendMessage(EMERGENCY, msg, Timestamp::now().microSecondsSinceEpoch());
        } else {
            sendMessage(priority, msg);
        }
    }

private:
    void onConnection(const TcpConnectionPtr& conn) {
        if (conn->connected()) {
            connection_ = conn;
            connected_ = true;
            stats_->successfulConnections++;
            
            // 发送初始注册信息
            char initMsg[100];
            snprintf(initMsg, sizeof(initMsg),
                     "{\"id\":\"%s\",\"type\":\"test_vehicle\",\"latitude\":39.9042,\"longitude\":116.4074}",
                     clientId_.c_str());
            
            MessageHeader header;
            memset(&header, 0, sizeof(header));
            header.version = 0x01;
            header.priority = HIGH;
            header.terminalType = VEHICLE;
            strncpy(header.sourceId, clientId_.c_str(), sizeof(header.sourceId) - 1);
            strncpy(header.targetId, "PROXY_SERVER", sizeof(header.targetId) - 1);
            header.bodyLength = static_cast<uint32_t>(strlen(initMsg));
            
            Buffer buf;
            buf.append(reinterpret_cast<const char*>(&header), sizeof(header));
            buf.append(initMsg);
            conn->send(&buf);
            
        } else {
            connection_.reset();
            connected_ = false;
            stats_->failedConnections++;
        }
    }

    void onMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp receiveTime) {
        std::string msg = buf->retrieveAllAsString();
        stats_->totalMessagesReceived++;
        
        // 检查是否是紧急消息的响应
        if (msg.find("emergency") != std::string::npos) {
            uint64_t receiveTimeUs = receiveTime.microSecondsSinceEpoch();
            
            std::lock_guard<std::mutex> lock(sendTimeMutex_);
            if (!sendTimes_.empty()) {
                uint64_t sendTimeUs = sendTimes_.front();
                sendTimes_.pop_front();
                
                uint64_t latency = receiveTimeUs - sendTimeUs;
                
                std::lock_guard<std::mutex> lockStats(stats_->latencyMutex);
                stats_->latencySamples.push_back(latency);
                stats_->averageLatency = (stats_->averageLatency + latency) / 2;
            }
        }
    }

    TcpClient client_;
    EventLoop* loop_;
    TcpConnectionPtr connection_;
    std::string clientId_;
    TestStats* stats_;
    bool connected_;
    std::deque<uint64_t> sendTimes_;
    std::mutex sendTimeMutex_;
};

// 运行连接测试
void runConnectionTest(const std::string& serverIp, uint16_t serverPort, 
                      int numClients, TestStats& stats) {
    LOG_INFO << "Starting connection test with " << numClients << " clients...";
    
    std::vector<std::unique_ptr<EventLoop>> loops;
    std::vector<std::unique_ptr<PerformanceClient>> clients;
    std::vector<std::thread> threads;
    
    // 创建多个事件循环和客户端
    for (int i = 0; i < numClients; ++i) {
        loops.emplace_back(new EventLoop);
        InetAddress serverAddr(serverIp, serverPort);
        std::string clientId = "TEST_VEHICLE_" + std::to_string(i);
        clients.emplace_back(new PerformanceClient(loops.back().get(), serverAddr, clientId, &stats));
    }
    
    // 启动所有客户端连接
    auto startTime = Timestamp::now();
    
    for (int i = 0; i < numClients; ++i) {
        clients[i]->connect();
        // 控制连接速率，避免瞬间压力过大
        if (i % 100 == 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    
    // 等待连接完成
    std::this_thread::sleep_for(std::chrono::seconds(5));
    
    // 检查连接状态
    int connectedCount = 0;
    for (auto& client : clients) {
        if (client->isConnected()) {
            connectedCount++;
        }
    }
    
    auto endTime = Timestamp::now();
    double elapsed = (endTime - startTime).seconds();
    
    LOG_INFO << "Connection test completed:";
    LOG_INFO << "Total clients: " << numClients;
    LOG_INFO << "Connected: " << connectedCount;
    LOG_INFO << "Connection rate: " << (numClients / elapsed) << " clients/sec";
    LOG_INFO << "Elapsed time: " << elapsed << " sec";
    
    // 断开所有连接
    for (auto& client : clients) {
        client->disconnect();
    }
    
    std::this_thread::sleep_for(std::chrono::seconds(2));
}

// 运行消息吞吐量测试
void runThroughputTest(const std::string& serverIp, uint16_t serverPort, 
                      int numClients, int messagesPerClient, TestStats& stats) {
    LOG_INFO << "Starting throughput test with " << numClients << " clients, " 
             << messagesPerClient << " messages each...";
    
    std::vector<std::unique_ptr<EventLoop>> loops;
    std::vector<std::unique_ptr<PerformanceClient>> clients;
    std::vector<std::thread> threads;
    
    // 创建并连接客户端
    for (int i = 0; i < numClients; ++i) {
        loops.emplace_back(new EventLoop);
        InetAddress serverAddr(serverIp, serverPort);
        std::string clientId = "TEST_VEHICLE_" + std::to_string(i);
        clients.emplace_back(new PerformanceClient(loops.back().get(), serverAddr, clientId, &stats));
        clients[i]->connect();
        
        if (i % 100 == 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    
    // 等待所有客户端连接
    std::this_thread::sleep_for(std::chrono::seconds(3));
    
    // 检查连接状态
    int connectedCount = 0;
    for (auto& client : clients) {
        if (client->isConnected()) {
            connectedCount++;
        }
    }
    
    if (connectedCount != numClients) {
        LOG_WARN << "Not all clients connected, expected " << numClients 
                 << ", got " << connectedCount;
        return;
    }
    
    // 开始发送消息
    auto startTime = Timestamp::now();
    
    for (int i = 0; i < numClients; ++i) {
        if (clients[i]->isConnected()) {
            threads.emplace_back([&, i]() {
                for (int j = 0; j < messagesPerClient; ++j) {
                    // 混合发送不同优先级的消息
                    MessagePriority priority;
                    if (j % 10 == 0) {
                        priority = EMERGENCY;
                    } else if (j % 5 == 0) {
                        priority = HIGH;
                    } else {
                        priority = MEDIUM;
                    }
                    clients[i]->sendTestMessage(priority);
                    std::this_thread::sleep_for(std::chrono::microseconds(100));
                }
            });
        }
    }
    
    // 等待所有线程完成
    for (auto& thread : threads) {
        thread.join();
    }
    
    // 等待消息处理完成
    std::this_thread::sleep_for(std::chrono::seconds(5));
    
    auto endTime = Timestamp::now();
    double elapsed = (endTime - startTime).seconds();
    uint64_t totalMessages = stats.totalMessagesSent;
    
    LOG_INFO << "Throughput test completed:";
    LOG_INFO << "Total messages sent: " << totalMessages;
    LOG_INFO << "Messages received: " << stats.totalMessagesReceived;
    LOG_INFO << "Emergency messages: " << stats.emergencyMessagesSent;
    LOG_INFO << "Throughput: " << (totalMessages / elapsed) << " messages/sec";
    LOG_INFO << "Elapsed time: " << elapsed << " sec";
    
    // 断开所有连接
    for (auto& client : clients) {
        client->disconnect();
    }
    
    std::this_thread::sleep_for(std::chrono::seconds(2));
}

// 运行延迟测试
void runLatencyTest(const std::string& serverIp, uint16_t serverPort, 
                   int numClients, TestStats& stats) {
    LOG_INFO << "Starting latency test with " << numClients << " clients...";
    
    std::vector<std::unique_ptr<EventLoop>> loops;
    std::vector<std::unique_ptr<PerformanceClient>> clients;
    
    // 创建并连接客户端
    for (int i = 0; i < numClients; ++i) {
        loops.emplace_back(new EventLoop);
        InetAddress serverAddr(serverIp, serverPort);
        std::string clientId = "TEST_VEHICLE_" + std::to_string(i);
        clients.emplace_back(new PerformanceClient(loops.back().get(), serverAddr, clientId, &stats));
        clients[i]->connect();
        
        if (i % 100 == 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    
    // 等待所有客户端连接
    std::this_thread::sleep_for(std::chrono::seconds(3));
    
    // 发送紧急消息测试延迟
    auto startTime = Timestamp::now();
    
    for (auto& client : clients) {
        if (client->isConnected()) {
            client->sendTestMessage(EMERGENCY);
        }
    }
    
    // 等待响应
    std::this_thread::sleep_for(std::chrono::seconds(10));
    
    auto endTime = Timestamp::now();
    
    // 分析延迟数据
    std::lock_guard<std::mutex> lock(stats.latencyMutex);
    
    if (!stats.latencySamples.empty()) {
        std::sort(stats.latencySamples.begin(), stats.latencySamples.end());
        
        uint64_t minLatency = stats.latencySamples.front();
        uint64_t maxLatency = stats.latencySamples.back();
        uint64_t avgLatency = 0;
        
        for (auto latency : stats.latencySamples) {
            avgLatency += latency;
        }
        avgLatency /= stats.latencySamples.size();
        
        // 计算95分位数
        uint64_t p95Latency = stats.latencySamples[stats.latencySamples.size() * 0.95];
        
        LOG_INFO << "Latency test completed:";
        LOG_INFO << "Valid samples: " << stats.latencySamples.size();
        LOG_INFO << "Minimum latency: " << minLatency << " us";
        LOG_INFO << "Maximum latency: " << maxLatency << " us";
        LOG_INFO << "Average latency: " << avgLatency << " us";
        LOG_INFO << "95th percentile: " << p95Latency << " us";
        LOG_INFO << "SLA compliance (≤50ms): " 
                 << (p95Latency <= 50000 ? "PASS" : "FAIL");
    } else {
        LOG_WARN << "No latency samples collected";
    }
    
    // 断开所有连接
    for (auto& client : clients) {
        client->disconnect();
    }
    
    std::this_thread::sleep_for(std::chrono::seconds(2));
}

int main(int argc, char* argv[]) {
    // 初始化日志
    Logger::setLogLevel(Logger::INFO);

    if (argc < 3) {
        std::cerr << "Usage: " << argv[0] << " <server_ip> <server_port> [test_type]" << std::endl;
        std::cerr << "Test types: connection, throughput, latency, all" << std::endl;
        std::cerr << "Example: " << argv[0] << " 127.0.0.1 9000 all" << std::endl;
        return 1;
    }
    
    std::string serverIp = argv[1];
    uint16_t serverPort = static_cast<uint16_t>(atoi(argv[2]));
    std::string testType = (argc > 3) ? argv[3] : "all";
    
    TestStats stats;
    
    LOG_INFO << "Performance Test Starting...";
    LOG_INFO << "Server: " << serverIp << ":" << serverPort;
    LOG_INFO << "Test type: " << testType;
    
    try {
        if (testType == "connection" || testType == "all") {
            runConnectionTest(serverIp, serverPort, 1000, stats);
            std::this_thread::sleep_for(std::chrono::seconds(2));
        }
        
        if (testType == "throughput" || testType == "all") {
            runThroughputTest(serverIp, serverPort, 100, 1000, stats);
            std::this_thread::sleep_for(std::chrono::seconds(2));
        }
        
        if (testType == "latency" || testType == "all") {
            runLatencyTest(serverIp, serverPort, 100, stats);
        }
        
        LOG_INFO << "All tests completed successfully!";
        
    } catch (const std::exception& e) {
        LOG_ERROR << "Test failed: " << e.what();
        return 1;
    }
    
    return 0;
}
