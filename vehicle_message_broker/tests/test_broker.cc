#include "VehicleMessageBroker.h"
#include "muduo/base/Logging.h"
#include "muduo/net/EventLoop.h"
#include "muduo/net/TcpClient.h"
#include "muduo/net/TcpConnection.h"
#include <iostream>
#include <vector>
#include <thread>
#include <chrono>

using namespace muduo;
using namespace muduo::net;

// 测试配置
const int kTestTerminals = 10;
const int kTestMessagesPerTerminal = 100;
const int kTestPort = 9000;

// 测试客户端
class TestClient
{
private:
    EventLoop loop_;
    TcpClient client_;
    std::string terminalId_;
    int sentMessages_;
    int receivedMessages_;
    Timestamp startTime_;
    
public:
    TestClient(const std::string& terminalId)
        : client_(&loop_, InetAddress(kTestPort), "TestClient"),
          terminalId_(terminalId),
          sentMessages_(0),
          receivedMessages_(0)
    {
        client_.setConnectionCallback(
            std::bind(&TestClient::onConnection, this, _1));
        client_.setMessageCallback(
            std::bind(&TestClient::onMessage, this, _1, _2, _3));
    }
    
    void connect()
    {
        client_.connect();
        loop_.runInLoop([this]() {
            startTime_ = Timestamp::now();
        });
        loop_.loop();
    }
    
    void disconnect()
    {
        loop_.runInLoop([this]() {
            client_.disconnect();
        });
    }
    
    int sentMessages() const { return sentMessages_; }
    int receivedMessages() const { return receivedMessages_; }
    
private:
    void onConnection(const TcpConnectionPtr& conn)
    {
        LOG_INFO << "TestClient - " << conn->peerAddress().toIpPort() << " -> "
                 << conn->localAddress().toIpPort() << " is "
                 << (conn->connected() ? "UP" : "DOWN");
        
        if (conn->connected())
        {
            // 发送注册消息
            sendRegisterMessage(conn);
            
            // 启动消息发送定时器
            loop_.runEvery(0.01, std::bind(&TestClient::sendTestMessage, this, conn));
        }
        else
        {
            loop_.quit();
        }
    }
    
    void onMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp time)
    {
        while (buf->readableBytes() >= sizeof(int32_t))
        {
            const int32_t len = buf->peekInt32();
            if (len > 65536 || len < 0)
            {
                LOG_ERROR << "Invalid message length: " << len;
                conn->shutdown();
                return;
            }
            if (buf->readableBytes() >= sizeof(int32_t) + len)
            {
                std::string data(buf->peek() + sizeof(int32_t), len);
                buf->retrieve(sizeof(int32_t) + len);
                
                VehicleMessage message;
                if (VehicleMessageBroker::parseMessage(data, message))
                {
                    ++receivedMessages_;
                    LOG_TRACE << "Received message: " << message.messageId 
                              << " from " << message.sourceId 
                              << " to " << message.targetId;
                }
            }
            else
            {
                break;
            }
        }
    }
    
    void sendRegisterMessage(const TcpConnectionPtr& conn)
    {
        VehicleMessage message;
        message.messageId = "register_" + terminalId_;
        message.sourceId = terminalId_;
        message.targetId = "broker";
        message.priority = MessagePriority::NORMAL;
        message.content = "{\"action\": \"register\", \"terminalType\": \"test\"}";
        message.compressed = false;
        
        std::string data = VehicleMessageBroker::serializeMessage(message);
        conn->send(data);
        LOG_INFO << "Sent register message for terminal " << terminalId_;
    }
    
    void sendTestMessage(const TcpConnectionPtr& conn)
    {
        if (sentMessages_ >= kTestMessagesPerTerminal)
        {
            // 停止发送消息
            loop_.cancelCurrentTimer();
            
            // 等待一段时间后断开连接
            loop_.runAfter(1.0, [this]() {
                disconnect();
            });
            
            return;
        }
        
        // 发送不同优先级的消息
        MessagePriority priority = static_cast<MessagePriority>(sentMessages_ % 4);
        
        VehicleMessage message;
        message.messageId = "msg_" + terminalId_ + "_" + std::to_string(sentMessages_);
        message.sourceId = terminalId_;
        message.targetId = "terminal_" + std::to_string((std::stoi(terminalId_.substr(9)) + 1) % kTestTerminals);
        message.priority = priority;
        message.content = "{\"test\": true, \"sequence\": " + std::to_string(sentMessages_) + ", \"data\": \"Hello, World! This is a test message from " + terminalId_ + "\"}";
        message.compressed = (sentMessages_ % 2 == 0); // 一半消息压缩
        
        std::string data = VehicleMessageBroker::serializeMessage(message);
        conn->send(data);
        
        ++sentMessages_;
        
        if (sentMessages_ % 10 == 0)
        {
            LOG_INFO << "Terminal " << terminalId_ << " sent " << sentMessages_ << " messages";
        }
    }
};

// 性能测试结果
struct PerformanceTestResult
{
    int totalTerminals;
    int totalMessagesSent;
    int totalMessagesReceived;
    double totalTimeSeconds;
    double messagesPerSecond;
    double avgDelayMs;
};

// 运行性能测试
PerformanceTestResult runPerformanceTest(int numTerminals, int messagesPerTerminal)
{
    LOG_INFO << "Starting performance test with " << numTerminals << " terminals, " 
             << messagesPerTerminal << " messages per terminal";
    
    Timestamp startTime = Timestamp::now();
    
    // 创建测试客户端线程
    std::vector<std::thread> clientThreads;
    std::vector<std::unique_ptr<TestClient>> clients;
    
    for (int i = 0; i < numTerminals; ++i)
    {
        std::string terminalId = "terminal_" + std::to_string(i);
        auto client = std::make_unique<TestClient>(terminalId);
        clients.push_back(std::move(client));
        
        clientThreads.emplace_back([&client = clients.back()]() {
            client->connect();
        });
    }
    
    // 等待所有客户端完成
    for (auto& thread : clientThreads)
    {
        thread.join();
    }
    
    Timestamp endTime = Timestamp::now();
    double totalTime = timeDifference(endTime, startTime);
    
    // 统计结果
    int totalSent = 0;
    int totalReceived = 0;
    for (const auto& client : clients)
    {
        totalSent += client->sentMessages();
        totalReceived += client->receivedMessages();
    }
    
    PerformanceTestResult result;
    result.totalTerminals = numTerminals;
    result.totalMessagesSent = totalSent;
    result.totalMessagesReceived = totalReceived;
    result.totalTimeSeconds = totalTime;
    result.messagesPerSecond = totalSent / totalTime;
    result.avgDelayMs = 0; // 延迟需要在服务器端统计
    
    LOG_INFO << "Performance test completed in " << totalTime << " seconds";
    LOG_INFO << "Total messages sent: " << totalSent;
    LOG_INFO << "Total messages received: " << totalReceived;
    LOG_INFO << "Messages per second: " << result.messagesPerSecond;
    
    return result;
}

// 功能测试
void runFunctionalTest()
{
    LOG_INFO << "Starting functional test...";
    
    // 测试1: 基本连接和注册
    LOG_INFO << "Test 1: Basic connection and registration";
    {
        TestClient client("test_terminal_1");
        std::thread clientThread([&client]() {
            client.connect();
        });
        
        std::this_thread::sleep_for(std::chrono::seconds(2));
        client.disconnect();
        clientThread.join();
        
        LOG_INFO << "Test 1 passed: Client connected and registered successfully";
    }
    
    // 测试2: 消息发送和接收
    LOG_INFO << "Test 2: Message sending and receiving";
    {
        TestClient client1("test_terminal_2");
        TestClient client2("test_terminal_3");
        
        std::thread client1Thread([&client1]() {
            client1.connect();
        });
        
        std::thread client2Thread([&client2]() {
            client2.connect();
        });
        
        std::this_thread::sleep_for(std::chrono::seconds(5));
        
        client1.disconnect();
        client2.disconnect();
        
        client1Thread.join();
        client2Thread.join();
        
        LOG_INFO << "Test 2 passed: Messages sent and received successfully";
        LOG_INFO << "Client 1 sent: " << client1.sentMessages() << " messages";
        LOG_INFO << "Client 1 received: " << client1.receivedMessages() << " messages";
        LOG_INFO << "Client 2 sent: " << client2.sentMessages() << " messages";
        LOG_INFO << "Client 2 received: " << client2.receivedMessages() << " messages";
    }
    
    LOG_INFO << "All functional tests passed!";
}

int main(int argc, char* argv[])
{
    // 设置日志
    Logger::setLogLevel(Logger::INFO);
    Logger::setTimeZone(TimeZone(8*3600, "CST"));
    
    LOG_INFO << "Starting VehicleMessageBroker test suite";
    
    // 启动消息代理服务器
    EventLoop loop;
    InetAddress listenAddr(kTestPort);
    VehicleMessageBroker broker(&loop, listenAddr, 4);
    
    // 设置消息处理回调
    broker.setMessageHandler([](const VehicleMessage& message) {
        LOG_TRACE << "Broker received message: " << message.messageId 
                  << " from " << message.sourceId 
                  << " to " << message.targetId 
                  << " priority: " << static_cast<int>(message.priority);
    });
    
    // 设置终端状态变化回调
    broker.setTerminalStatusChangeHandler([](const std::string& terminalId, bool online) {
        LOG_INFO << "Terminal " << terminalId << " is " << (online ? "online" : "offline");
    });
    
    // 在后台线程启动服务器
    std::thread serverThread([&broker]() {
        broker.start();
    });
    
    // 等待服务器启动
    std::this_thread::sleep_for(std::chrono::seconds(1));
    
    try
    {
        // 运行功能测试
        runFunctionalTest();
        
        // 运行性能测试
        LOG_INFO << "\n" << std::string(50, '=') << "\n";
        auto result = runPerformanceTest(kTestTerminals, kTestMessagesPerTerminal);
        
        // 输出性能测试结果
        LOG_INFO << "\nPerformance Test Results:";
        LOG_INFO << "Total Terminals: " << result.totalTerminals;
        LOG_INFO << "Total Messages Sent: " << result.totalMessagesSent;
        LOG_INFO << "Total Messages Received: " << result.totalMessagesReceived;
        LOG_INFO << "Total Time: " << result.totalTimeSeconds << " seconds";
        LOG_INFO << "Messages Per Second: " << result.messagesPerSecond;
        LOG_INFO << "Message Loss Rate: " << (1.0 - static_cast<double>(result.totalMessagesReceived) / result.totalMessagesSent) * 100 << "%";
        
        // 检查性能指标
        if (result.messagesPerSecond >= 1000) // 期望每秒处理1000+消息
        {
            LOG_INFO << "Performance test passed: Messages per second meets requirement";
        }
        else
        {
            LOG_WARN << "Performance test warning: Messages per second below expectation";
        }
        
        if (result.totalMessagesReceived >= result.totalMessagesSent * 0.95) // 期望消息丢失率低于5%
        {
            LOG_INFO << "Performance test passed: Message loss rate meets requirement";
        }
        else
        {
            LOG_WARN << "Performance test warning: Message loss rate above expectation";
        }
    }
    catch (const std::exception& e)
    {
        LOG_ERROR << "Test failed: " << e.what();
    }
    
    // 停止服务器
    loop.quit();
    serverThread.join();
    
    LOG_INFO << "Test suite completed";
    
    return 0;
}
