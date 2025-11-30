#include <muduo/net/EventLoop.h>
#include <muduo/net/TcpClient.h>
#include <muduo/net/UdpSocket.h>
#include <muduo/base/Logging.h>
#include <muduo/base/Thread.h>
#include <muduo/base/CountDownLatch.h>
#include <iostream>
#include <string>
#include <vector>
#include <thread>
#include <chrono>
#include <atomic>
#include <random>

using namespace muduo;
using namespace muduo::net;

// 性能测试结果
struct PerformanceResult {
    int totalConnections; // 总连接数
    int activeConnections; // 活跃连接数
    int totalMessages; // 总消息数
    int successfulMessages; // 成功处理的消息数
    double averageLatency; // 平均延迟(ms)
    double maxLatency; // 最大延迟(ms)
    double minLatency; // 最小延迟(ms)
    double throughput; // 吞吐量(消息/秒)
};

// TCP客户端性能测试类
class TcpClientPerformanceTest {
public:
    TcpClientPerformanceTest(EventLoop* loop, const InetAddress& serverAddr, int clientId)
        : client_(loop, serverAddr, "TcpClientPerformanceTest" + std::to_string(clientId)),
          clientId_(clientId),
          connected_(false),
          messagesSent_(0),
          messagesReceived_(0),
          totalLatency_(0.0),
          maxLatency_(0.0),
          minLatency_(1000.0) {
        client_.setConnectionCallback(
            std::bind(&TcpClientPerformanceTest::onConnection, this, std::placeholders::_1));
        client_.setMessageCallback(
            std::bind(&TcpClientPerformanceTest::onMessage, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
        client_.enableRetry();
    }

    void connect() {
        client_.connect();
    }

    void sendMessage() {
        if (connected_) {
            // 生成VendorA协议数据
            std::string data = "VA";
            data += "dev" + std::to_string(clientId_).substr(0, 6);
            data += "01";
            uint32_t payloadLength = htonl(16);
            data.append(reinterpret_cast<const char*>(&payloadLength), sizeof(payloadLength));
            
            // 添加时间戳到负载
            Timestamp sendTime = Timestamp::now();
            data.append(reinterpret_cast<const char*>(&sendTime), sizeof(sendTime));
            
            // 添加随机数据
            std::random_device rd;
            std::mt19937 gen(rd());
            std::uniform_int_distribution<> dis(0, 255);
            for (int i = 0; i < 8; ++i) {
                data += static_cast<char>(dis(gen));
            }
            
            client_.send(data);
            messagesSent_++;
            sendTimes_.push_back(sendTime);
        }
    }

    int getMessagesSent() const {
        return messagesSent_;
    }

    int getMessagesReceived() const {
        return messagesReceived_;
    }

    double getAverageLatency() const {
        return messagesReceived_ > 0 ? totalLatency_ / messagesReceived_ : 0.0;
    }

    double getMaxLatency() const {
        return maxLatency_;
    }

    double getMinLatency() const {
        return minLatency_;
    }

private:
    void onConnection(const TcpConnectionPtr& conn) {
        if (conn->connected()) {
            LOG_DEBUG << "TCP Client " << clientId_ << " connected to " << conn->peerAddress().toIpPort();
            connected_ = true;
        } else {
            LOG_DEBUG << "TCP Client " << clientId_ << " disconnected from " << conn->peerAddress().toIpPort();
            connected_ = false;
        }
    }

    void onMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp receiveTime) {
        std::string data(buf->retrieveAllAsString());
        
        // 解析响应中的时间戳
        if (data.size() >= sizeof(Timestamp)) {
            Timestamp sendTime;
            memcpy(&sendTime, data.c_str(), sizeof(sendTime));
            
            // 计算延迟
            double latency = timeDifference(receiveTime, sendTime) * 1000.0; // 转换为毫秒
            
            // 更新延迟统计
            totalLatency_ += latency;
            if (latency > maxLatency_) {
                maxLatency_ = latency;
            }
            if (latency < minLatency_) {
                minLatency_ = latency;
            }
            
            messagesReceived_++;
        }
    }

    TcpClient client_;
    int clientId_;
    bool connected_;
    int messagesSent_;
    int messagesReceived_;
    double totalLatency_;
    double maxLatency_;
    double minLatency_;
    std::vector<Timestamp> sendTimes_;
};

// UDP客户端性能测试类
class UdpClientPerformanceTest {
public:
    UdpClientPerformanceTest(EventLoop* loop, const InetAddress& serverAddr, int clientId)
        : loop_(loop),
          serverAddr_(serverAddr),
          clientId_(clientId),
          socket_(new UdpSocket(loop)),
          messagesSent_(0),
          messagesReceived_(0),
          totalLatency_(0.0),
          maxLatency_(0.0),
          minLatency_(1000.0) {
        socket_->bind(InetAddress(0));
        socket_->setMessageCallback(
            std::bind(&UdpClientPerformanceTest::onMessage, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
    }

    void sendMessage() {
        // 生成VendorC协议数据
        std::string data = "VC";
        data += "dev" + std::to_string(clientId_).substr(0, 6);
        data += "001";
        uint16_t payloadLength = htons(24);
        data.append(reinterpret_cast<const char*>(&payloadLength), sizeof(payloadLength));
        
        // 添加时间戳到负载
        Timestamp sendTime = Timestamp::now();
        data.append(reinterpret_cast<const char*>(&sendTime), sizeof(sendTime));
        
        // 添加随机数据
        std::random_device rd;
        std::mt19937 gen(rd());
        std::uniform_int_distribution<> dis(0, 255);
        for (int i = 0; i < 16; ++i) {
            data += static_cast<char>(dis(gen));
        }
        
        socket_->sendTo(data.c_str(), data.size(), serverAddr_);
        messagesSent_++;
        sendTimes_.push_back(sendTime);
    }

    int getMessagesSent() const {
        return messagesSent_;
    }

    int getMessagesReceived() const {
        return messagesReceived_;
    }

    double getAverageLatency() const {
        return messagesReceived_ > 0 ? totalLatency_ / messagesReceived_ : 0.0;
    }

    double getMaxLatency() const {
        return maxLatency_;
    }

    double getMinLatency() const {
        return minLatency_;
    }

private:
    void onMessage(const InetAddress& peerAddr, Buffer* buf, Timestamp receiveTime) {
        std::string data(buf->retrieveAllAsString());
        
        // 解析响应中的时间戳
        if (data.size() >= sizeof(Timestamp)) {
            Timestamp sendTime;
            memcpy(&sendTime, data.c_str(), sizeof(sendTime));
            
            // 计算延迟
            double latency = timeDifference(receiveTime, sendTime) * 1000.0; // 转换为毫秒
            
            // 更新延迟统计
            totalLatency_ += latency;
            if (latency > maxLatency_) {
                maxLatency_ = latency;
            }
            if (latency < minLatency_) {
                minLatency_ = latency;
            }
            
            messagesReceived_++;
        }
    }

    EventLoop* loop_;
    InetAddress serverAddr_;
    int clientId_;
    std::unique_ptr<UdpSocket> socket_;
    int messagesSent_;
    int messagesReceived_;
    double totalLatency_;
    double maxLatency_;
    double minLatency_;
    std::vector<Timestamp> sendTimes_;
};

// 性能测试主函数
int main(int argc, char* argv[]) {
    // 初始化日志
    Logger::setLogLevel(Logger::WARN);

    // 测试参数
    int tcpClientCount = 1000; // TCP客户端数量
    int udpClientCount = 1000; // UDP客户端数量
    int messageRate = 10; // 每个客户端每秒发送的消息数
    int testDuration = 60; // 测试持续时间(秒)

    // 解析命令行参数
    if (argc >= 2) {
        tcpClientCount = atoi(argv[1]);
    }
    if (argc >= 3) {
        udpClientCount = atoi(argv[2]);
    }
    if (argc >= 4) {
        messageRate = atoi(argv[3]);
    }
    if (argc >= 5) {
        testDuration = atoi(argv[4]);
    }

    // 网关服务器地址
    InetAddress tcpServerAddr("127.0.0.1", 8888);
    InetAddress udpServerAddr("127.0.0.1", 8889);

    // 性能测试结果
    PerformanceResult result;
    result.totalConnections = tcpClientCount + udpClientCount;
    result.activeConnections = 0;
    result.totalMessages = 0;
    result.successfulMessages = 0;
    result.averageLatency = 0.0;
    result.maxLatency = 0.0;
    result.minLatency = 1000.0;
    result.throughput = 0.0;

    // 创建TCP客户端
    std::vector<std::unique_ptr<TcpClientPerformanceTest>> tcpClients;
    std::vector<std::unique_ptr<EventLoopThread>> tcpEventLoops;
    
    for (int i = 0; i < tcpClientCount; ++i) {
        auto eventLoopThread = std::make_unique<EventLoopThread>();
        EventLoop* loop = eventLoopThread->startLoop();
        
        auto client = std::make_unique<TcpClientPerformanceTest>(loop, tcpServerAddr, i);
        client->connect();
        
        tcpClients.push_back(std::move(client));
        tcpEventLoops.push_back(std::move(eventLoopThread));
    }

    // 创建UDP客户端
    std::vector<std::unique_ptr<UdpClientPerformanceTest>> udpClients;
    std::vector<std::unique_ptr<EventLoopThread>> udpEventLoops;
    
    for (int i = 0; i < udpClientCount; ++i) {
        auto eventLoopThread = std::make_unique<EventLoopThread>();
        EventLoop* loop = eventLoopThread->startLoop();
        
        auto client = std::make_unique<UdpClientPerformanceTest>(loop, udpServerAddr, i);
        
        udpClients.push_back(std::move(client));
        udpEventLoops.push_back(std::move(eventLoopThread));
    }

    // 等待连接建立
    std::this_thread::sleep_for(std::chrono::seconds(5));

    // 启动测试计时器
    Timestamp testStartTime = Timestamp::now();

    // 发送消息线程
    std::atomic<bool> testRunning(true);
    
    std::thread sendThread([&]() {
        int messageInterval = 1000 / messageRate; // 消息发送间隔(毫秒)
        
        while (testRunning) {
            Timestamp currentTime = Timestamp::now();
            
            // 检查测试是否超时
            if (timeDifference(currentTime, testStartTime) >= testDuration) {
                testRunning = false;
                break;
            }
            
            // 发送TCP消息
            for (auto& client : tcpClients) {
                client->sendMessage();
            }
            
            // 发送UDP消息
            for (auto& client : udpClients) {
                client->sendMessage();
            }
            
            // 等待下一次发送
            std::this_thread::sleep_for(std::chrono::milliseconds(messageInterval));
        }
    });

    // 等待测试完成
    sendThread.join();

    // 收集测试结果
    int totalMessagesSent = 0;
    int totalMessagesReceived = 0;
    double totalLatency = 0.0;
    double maxLatency = 0.0;
    double minLatency = 1000.0;
    
    // 收集TCP客户端结果
    for (auto& client : tcpClients) {
        totalMessagesSent += client->getMessagesSent();
        totalMessagesReceived += client->getMessagesReceived();
        
        if (client->getMessagesReceived() > 0) {
            totalLatency += client->getAverageLatency() * client->getMessagesReceived();
            
            if (client->getMaxLatency() > maxLatency) {
                maxLatency = client->getMaxLatency();
            }
            
            if (client->getMinLatency() < minLatency) {
                minLatency = client->getMinLatency();
            }
        }
    }
    
    // 收集UDP客户端结果
    for (auto& client : udpClients) {
        totalMessagesSent += client->getMessagesSent();
        totalMessagesReceived += client->getMessagesReceived();
        
        if (client->getMessagesReceived() > 0) {
            totalLatency += client->getAverageLatency() * client->getMessagesReceived();
            
            if (client->getMaxLatency() > maxLatency) {
                maxLatency = client->getMaxLatency();
            }
            
            if (client->getMinLatency() < minLatency) {
                minLatency = client->getMinLatency();
            }
        }
    }
    
    // 计算性能指标
    result.totalMessages = totalMessagesSent;
    result.successfulMessages = totalMessagesReceived;
    result.averageLatency = totalMessagesReceived > 0 ? totalLatency / totalMessagesReceived : 0.0;
    result.maxLatency = maxLatency;
    result.minLatency = minLatency;
    result.throughput = totalMessagesReceived / static_cast<double>(testDuration);

    // 输出性能测试结果
    std::cout << "\n=== 性能测试结果 ===\n";
    std::cout << "总连接数: " << result.totalConnections << std::endl;
    std::cout << "总消息数: " << result.totalMessages << std::endl;
    std::cout << "成功处理的消息数: " << result.successfulMessages << std::endl;
    std::cout << "消息成功率: " << (result.totalMessages > 0 ? static_cast<double>(result.successfulMessages) / result.totalMessages * 100 : 0.0) << "%" << std::endl;
    std::cout << "平均延迟: " << result.averageLatency << " ms" << std::endl;
    std::cout << "最大延迟: " << result.maxLatency << " ms" << std::endl;
    std::cout << "最小延迟: " << result.minLatency << " ms" << std::endl;
    std::cout << "吞吐量: " << result.throughput << " 消息/秒" << std::endl;
    std::cout << "=====================\n";

    // 检查延迟是否满足要求
    if (result.averageLatency <= 10.0) {
        std::cout << "✓ 平均延迟满足要求(≤10ms)\n";
    } else {
        std::cout << "✗ 平均延迟不满足要求(>10ms)\n";
    }

    return 0;
}
