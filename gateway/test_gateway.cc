#include <muduo/net/EventLoop.h>
#include <muduo/net/TcpClient.h>
#include <muduo/net/UdpSocket.h>
#include <muduo/base/Logging.h>
#include <iostream>
#include <string>
#include <thread>
#include <chrono>

using namespace muduo;
using namespace muduo::net;

// TCP客户端测试类
class TcpClientTest {
public:
    TcpClientTest(EventLoop* loop, const InetAddress& serverAddr)
        : client_(loop, serverAddr, "TcpClientTest") {
        client_.setConnectionCallback(
            std::bind(&TcpClientTest::onConnection, this, std::placeholders::_1));
        client_.setMessageCallback(
            std::bind(&TcpClientTest::onMessage, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
        client_.enableRetry();
    }

    void connect() {
        client_.connect();
    }

    void sendData(const std::string& data) {
        if (connection_) {
            connection_->send(data);
        }
    }

private:
    void onConnection(const TcpConnectionPtr& conn) {
        if (conn->connected()) {
            LOG_INFO << "TCP Client connected to " << conn->peerAddress().toIpPort();
            connection_ = conn;
        } else {
            LOG_INFO << "TCP Client disconnected from " << conn->peerAddress().toIpPort();
            connection_.reset();
        }
    }

    void onMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp receiveTime) {
        std::string data(buf->retrieveAllAsString());
        LOG_INFO << "TCP Client received message: " << data;
    }

    TcpClient client_;
    TcpConnectionPtr connection_;
};

// UDP客户端测试类
class UdpClientTest {
public:
    UdpClientTest(EventLoop* loop, const InetAddress& serverAddr)
        : loop_(loop),
          serverAddr_(serverAddr),
          socket_(new UdpSocket(loop)) {
        socket_->bind(InetAddress(0));
        socket_->setMessageCallback(
            std::bind(&UdpClientTest::onMessage, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
    }

    void sendData(const std::string& data) {
        socket_->sendTo(data.c_str(), data.size(), serverAddr_);
    }

private:
    void onMessage(const InetAddress& peerAddr, Buffer* buf, Timestamp receiveTime) {
        std::string data(buf->retrieveAllAsString());
        LOG_INFO << "UDP Client received message from " << peerAddr.toIpPort() << ": " << data;
    }

    EventLoop* loop_;
    InetAddress serverAddr_;
    std::unique_ptr<UdpSocket> socket_;
};

int main(int argc, char* argv[]) {
    // 初始化日志
    Logger::setLogLevel(Logger::INFO);

    LOG_INFO << "Test program starting...";

    // 网关服务器地址
    InetAddress serverAddr("127.0.0.1", 8888);
    InetAddress udpServerAddr("127.0.0.1", 8889);

    // 创建事件循环
    EventLoop loop;

    // 创建TCP客户端
    TcpClientTest tcpClient(&loop, serverAddr);
    tcpClient.connect();

    // 创建UDP客户端
    UdpClientTest udpClient(&loop, udpServerAddr);

    // 启动发送线程
    std::thread sendThread([&tcpClient, &udpClient]() {
        // 等待连接建立
        std::this_thread::sleep_for(std::chrono::seconds(1));

        // 测试VendorA协议数据
        std::string vendorAData = "VA";
        vendorAData += "device001";
        vendorAData += "01";
        uint32_t payloadLength = htonl(10);
        vendorAData.append(reinterpret_cast<const char*>(&payloadLength), sizeof(payloadLength));
        vendorAData += "1234567890";

        // 测试VendorB协议数据
        std::string vendorBData = "VB";
        vendorBData += "1";
        vendorBData += "device000002";
        vendorBData += "abcdefghij";

        // 测试VendorC协议数据
        std::string vendorCData = "VC";
        vendorCData += "dev003";
        vendorCData += "001";
        uint16_t payloadLengthC = htons(8);
        vendorCData.append(reinterpret_cast<const char*>(&payloadLengthC), sizeof(payloadLengthC));
        vendorCData += "xyz12345";

        // 发送TCP数据
        LOG_INFO << "Sending TCP data...";
        tcpClient.sendData(vendorAData);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        tcpClient.sendData(vendorBData);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));

        // 发送UDP数据
        LOG_INFO << "Sending UDP data...";
        udpClient.sendData(vendorCData);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));

        // 停止测试
        LOG_INFO << "Test program finished sending data...";
    });

    // 运行事件循环
    loop.loop();

    // 等待发送线程结束
    if (sendThread.joinable()) {
        sendThread.join();
    }

    return 0;
}
