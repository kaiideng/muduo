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
#include <vector>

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

class RoadsideClient {
public:
    RoadsideClient(EventLoop* loop, const InetAddress& serverAddr, const std::string& deviceId,
                   double latitude, double longitude, double coverageRadius = 500.0)
        : client_(loop, serverAddr, "RoadsideClient"),
          loop_(loop),
          deviceId_(deviceId),
          latitude_(latitude),
          longitude_(longitude),
          coverageRadius_(coverageRadius) {
        
        client_.setConnectionCallback(
            std::bind(&RoadsideClient::onConnection, this, _1));
        client_.setMessageCallback(
            std::bind(&RoadsideClient::onMessage, this, _1, _2, _3));
        
        // 设置重试连接
        client_.enableRetry();
    }

    void connect() {
        client_.connect();
    }

    void disconnect() {
        client_.disconnect();
    }

    void sendMessage(MessagePriority priority, const std::string& content, const std::string& targetId = "") {
        if (connection_ && connection_->connected()) {
            MessageHeader header;
            memset(&header, 0, sizeof(header));
            
            header.version = 0x01;
            header.priority = priority;
            header.terminalType = ROADSIDE;
            strncpy(header.sourceId, deviceId_.c_str(), sizeof(header.sourceId) - 1);
            
            if (!targetId.empty()) {
                strncpy(header.targetId, targetId.c_str(), sizeof(header.targetId) - 1);
            } else {
                // 区域广播
                strncpy(header.targetId, "BROADCAST", sizeof(header.targetId) - 1);
            }
            
            header.bodyLength = static_cast<uint32_t>(content.size());
            
            Buffer buf;
            buf.append(reinterpret_cast<const char*>(&header), sizeof(header));
            buf.append(content);
            
            connection_->send(&buf);
            
            const char* priorityStr[] = {"", "EMERGENCY", "HIGH", "MEDIUM", "LOW"};
            LOG_INFO << "Roadside " << deviceId_ << " sent " << priorityStr[priority] 
                     << " message to " << (targetId.empty() ? "BROADCAST" : targetId) 
                     << ": " << content;
        }
    }

    void sendTrafficInfo() {
        // 模拟交通信息（红绿灯状态、拥堵情况等）
        const char* lightColors[] = {"red", "yellow", "green"};
        const char* congestionLevels[] = {"low", "medium", "high"};
        
        char trafficInfo[200];
        snprintf(trafficInfo, sizeof(trafficInfo),
                 "{\"id\":\"%s\",\"type\":\"traffic_info\"," 
                 \"light_color\":\"%s\",\"congestion\":\"%s\"," 
                 \"speed_limit\":%d,\"latitude\":%.6f,\"longitude\":%.6f}",
                 deviceId_.c_str(),
                 lightColors[rand() % 3],
                 congestionLevels[rand() % 3],
                 rand() % 60 + 30,  // 限速 30-90 km/h
                 latitude_,
                 longitude_);
        
        sendMessage(HIGH, trafficInfo);
    }

    void sendWeatherInfo() {
        // 模拟天气信息
        const char* weatherTypes[] = {"sunny", "cloudy", "rainy", "snowy", "foggy"};
        
        char weatherInfo[200];
        snprintf(weatherInfo, sizeof(weatherInfo),
                 "{\"id\":\"%s\",\"type\":\"weather_info\"," 
                 \"condition\":\"%s\",\"temperature\":%d,\"humidity\":%d,\"wind_speed\":%.1f}",
                 deviceId_.c_str(),
                 weatherTypes[rand() % 5],
                 rand() % 40 - 10,  // 温度 -10~30°C
                 rand() % 100 + 1,   // 湿度 1-100%
                 (rand() % 300) / 10.0);  // 风速 0.0-29.9 m/s
        
        sendMessage(MEDIUM, weatherInfo);
    }

    void sendEmergencyAlert(const std::string& eventType) {
        // 模拟紧急事件告警（事故、施工等）
        char alert[200];
        snprintf(alert, sizeof(alert),
                 "{\"id\":\"%s\",\"type\":\"emergency\"," 
                 \"event_type\":\"%s\",\"description\":\"%s\"," 
                 \"latitude\":%.6f,\"longitude\":%.6f}",
                 deviceId_.c_str(),
                 eventType.c_str(),
                 (eventType == "accident" ? "交通事故，请减速绕行" : 
                  eventType == "construction" ? "道路施工，请绕行" : 
                  "紧急情况，请注意安全"),
                 latitude_,
                 longitude_);
        
        sendMessage(EMERGENCY, alert);
    }

private:
    void onConnection(const TcpConnectionPtr& conn) {
        LOG_INFO << "RoadsideClient - " << conn->peerAddress().toIpPort() << " is "
                 << (conn->connected() ? "UP" : "DOWN");

        if (conn->connected()) {
            connection_ = conn;
            
            // 发送初始注册信息
            char initMsg[200];
            snprintf(initMsg, sizeof(initMsg),
                     "{\"id\":\"%s\",\"type\":\"roadside\"," 
                     \"latitude\":%.6f,\"longitude\":%.6f,\"coverage_radius\":%.1f}",
                     deviceId_.c_str(),
                     latitude_,
                     longitude_,
                     coverageRadius_);
            
            MessageHeader header;
            memset(&header, 0, sizeof(header));
            header.version = 0x01;
            header.priority = HIGH;
            header.terminalType = ROADSIDE;
            strncpy(header.sourceId, deviceId_.c_str(), sizeof(header.sourceId) - 1);
            strncpy(header.targetId, "PROXY_SERVER", sizeof(header.targetId) - 1);
            header.bodyLength = static_cast<uint32_t>(strlen(initMsg));
            
            Buffer buf;
            buf.append(reinterpret_cast<const char*>(&header), sizeof(header));
            buf.append(initMsg);
            conn->send(&buf);
            
            LOG_INFO << "Roadside device " << deviceId_ << " connected and registered";
            LOG_INFO << "Coverage: " << coverageRadius_ << "m at (" 
                     << latitude_ << ", " << longitude_ << ")";
            
            // 启动信息发布线程
            publishThread_ = std::thread(&RoadsideClient::publishLoop, this);
        } else {
            connection_.reset();
            if (publishThread_.joinable()) {
                publishThread_.join();
            }
        }
    }

    void onMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp receiveTime) {
        std::string msg = buf->retrieveAllAsString();
        LOG_INFO << "Roadside " << deviceId_ << " received message: " << msg;
    }

    void publishLoop() {
        int counter = 0;
        while (connection_ && connection_->connected()) {
            // 每3秒发送交通信息
            sendTrafficInfo();
            
            // 每10秒发送天气信息
            if (counter % 3 == 0) {
                sendWeatherInfo();
            }
            
            // 15%概率发送紧急告警
            if (rand() % 100 < 15) {
                const char* eventTypes[] = {"accident", "construction", "obstacle"};
                sendEmergencyAlert(eventTypes[rand() % 3]);
            }
            
            counter++;
            std::this_thread::sleep_for(std::chrono::seconds(3));
        }
    }

    TcpClient client_;
    EventLoop* loop_;
    TcpConnectionPtr connection_;
    std::string deviceId_;
    double latitude_;
    double longitude_;
    double coverageRadius_;
    std::thread publishThread_;
};

int main(int argc, char* argv[]) {
    // 初始化随机数种子
    srand(time(nullptr));

    if (argc < 4) {
        std::cerr << "Usage: " << argv[0] << " <device_id> <latitude> <longitude> [server_ip] [server_port] [coverage_radius]" << std::endl;
        std::cerr << "Example: " << argv[0] << " RS_0001 39.9042 116.4074 127.0.0.1 9000 500" << std::endl;
        return 1;
    }

    std::string deviceId = argv[1];
    double latitude = atof(argv[2]);
    double longitude = atof(argv[3]);
    std::string serverIp = (argc > 4) ? argv[4] : "127.0.0.1";
    uint16_t serverPort = (argc > 5) ? static_cast<uint16_t>(atoi(argv[5])) : 9000;
    double coverageRadius = (argc > 6) ? atof(argv[6]) : 500.0;

    LOG_INFO << "Roadside Client Starting - ID: " << deviceId;
    LOG_INFO << "Location: (" << latitude << ", " << longitude << ")";
    LOG_INFO << "Coverage radius: " << coverageRadius << "m";
    LOG_INFO << "Connecting to server: " << serverIp << ":" << serverPort;

    EventLoop loop;
    InetAddress serverAddr(serverIp, serverPort);
    
    RoadsideClient client(&loop, serverAddr, deviceId, latitude, longitude, coverageRadius);
    client.connect();
    
    loop.loop();
    
    return 0;
}
