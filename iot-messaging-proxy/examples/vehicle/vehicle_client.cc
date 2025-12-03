#include "muduo/net/TcpClient.h"
#include "muduo/base/Logging.h"
#include "muduo/base/Thread.h"
#include "muduo/net/EventLoop.h"
#include "muduo/net/InetAddress.h"
#include <iostream>
#include <string>
#include <cstdlib>
#include <ctime>
#include <thread>
#include <chrono>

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

class VehicleClient {
public:
    VehicleClient(EventLoop* loop, const InetAddress& serverAddr, const std::string& vehicleId)
        : client_(loop, serverAddr, "VehicleClient"),
          loop_(loop),
          vehicleId_(vehicleId),
          latitude_(39.9042 + (rand() % 1000) / 10000.0),  // 北京附近随机位置
          longitude_(116.4074 + (rand() % 1000) / 10000.0) {
        
        client_.setConnectionCallback(
            std::bind(&VehicleClient::onConnection, this, _1));
        client_.setMessageCallback(
            std::bind(&VehicleClient::onMessage, this, _1, _2, _3));
        
        // 设置重试连接
        client_.enableRetry();
    }

    void connect() {
        client_.connect();
    }

    void disconnect() {
        client_.disconnect();
    }

    void sendMessage(MessagePriority priority, const std::string& content) {
        if (connection_ && connection_->connected()) {
            MessageHeader header;
            memset(&header, 0, sizeof(header));
            
            header.version = 0x01;
            header.priority = priority;
            header.terminalType = VEHICLE;
            strncpy(header.sourceId, vehicleId_.c_str(), sizeof(header.sourceId) - 1);
            strncpy(header.targetId, "CLOUD_SERVER", sizeof(header.targetId) - 1);
            header.bodyLength = static_cast<uint32_t>(content.size());
            
            Buffer buf;
            buf.append(reinterpret_cast<const char*>(&header), sizeof(header));
            buf.append(content);
            
            connection_->send(&buf);
            
            const char* priorityStr[] = {"", "EMERGENCY", "HIGH", "MEDIUM", "LOW"};
            LOG_INFO << "Vehicle " << vehicleId_ << " sent " << priorityStr[priority] 
                     << " message: " << content;
        }
    }

    void sendStatusUpdate() {
        // 模拟车辆状态更新
        char status[100];
        snprintf(status, sizeof(status), 
                 "{\"id\":\"%s\",\"speed\":%d,\"fuel\":%d,\"latitude\":%.6f,\"longitude\":%.6f}",
                 vehicleId_.c_str(),
                 rand() % 120 + 20,  // 速度 20-140 km/h
                 rand() % 100 + 1,    // 油量 1-100%
                 latitude_,
                 longitude_);
        
        sendMessage(MEDIUM, status);
    }

    void sendEmergencyAlert() {
        // 模拟紧急告警
        char alert[100];
        snprintf(alert, sizeof(alert),
                 "{\"id\":\"%s\",\"type\":\"collision\",\"latitude\":%.6f,\"longitude\":%.6f}",
                 vehicleId_.c_str(),
                 latitude_,
                 longitude_);
        
        sendMessage(EMERGENCY, alert);
    }

private:
    void onConnection(const TcpConnectionPtr& conn) {
        LOG_INFO << "VehicleClient - " << conn->peerAddress().toIpPort() << " is "
                 << (conn->connected() ? "UP" : "DOWN");

        if (conn->connected()) {
            connection_ = conn;
            
            // 发送初始位置信息
            char initMsg[100];
            snprintf(initMsg, sizeof(initMsg),
                     "{\"id\":\"%s\",\"type\":\"vehicle\",\"latitude\":%.6f,\"longitude\":%.6f}",
                     vehicleId_.c_str(),
                     latitude_,
                     longitude_);
            
            MessageHeader header;
            memset(&header, 0, sizeof(header));
            header.version = 0x01;
            header.priority = HIGH;
            header.terminalType = VEHICLE;
            strncpy(header.sourceId, vehicleId_.c_str(), sizeof(header.sourceId) - 1);
            strncpy(header.targetId, "PROXY_SERVER", sizeof(header.targetId) - 1);
            header.bodyLength = static_cast<uint32_t>(strlen(initMsg));
            
            Buffer buf;
            buf.append(reinterpret_cast<const char*>(&header), sizeof(header));
            buf.append(initMsg);
            conn->send(&buf);
            
            LOG_INFO << "Vehicle " << vehicleId_ << " connected and sent initial position";
            
            // 启动状态更新线程
            statusThread_ = std::thread(&VehicleClient::statusUpdateLoop, this);
        } else {
            connection_.reset();
            if (statusThread_.joinable()) {
                statusThread_.join();
            }
        }
    }

    void onMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp receiveTime) {
        std::string msg = buf->retrieveAllAsString();
        LOG_INFO << "Vehicle " << vehicleId_ << " received message: " << msg;
    }

    void statusUpdateLoop() {
        while (connection_ && connection_->connected()) {
            // 每5秒发送一次状态更新
            sendStatusUpdate();
            
            // 10%概率发送紧急告警
            if (rand() % 100 < 10) {
                sendEmergencyAlert();
            }
            
            std::this_thread::sleep_for(std::chrono::seconds(5));
        }
    }

    TcpClient client_;
    EventLoop* loop_;
    TcpConnectionPtr connection_;
    std::string vehicleId_;
    double latitude_;
    double longitude_;
    std::thread statusThread_;
};

int main(int argc, char* argv[]) {
    // 初始化随机数种子
    srand(time(nullptr));

    if (argc < 2) {
        std::cerr << "Usage: " << argv[0] << " <vehicle_id> [server_ip] [server_port]" << std::endl;
        std::cerr << "Example: " << argv[0] << " VEHICLE_0001 127.0.0.1 9000" << std::endl;
        return 1;
    }

    std::string vehicleId = argv[1];
    std::string serverIp = (argc > 2) ? argv[2] : "127.0.0.1";
    uint16_t serverPort = (argc > 3) ? static_cast<uint16_t>(atoi(argv[3])) : 9000;

    LOG_INFO << "Vehicle Client Starting - ID: " << vehicleId;
    LOG_INFO << "Connecting to server: " << serverIp << ":" << serverPort;

    EventLoop loop;
    InetAddress serverAddr(serverIp, serverPort);
    
    VehicleClient client(&loop, serverAddr, vehicleId);
    client.connect();
    
    loop.loop();
    
    return 0;
}
