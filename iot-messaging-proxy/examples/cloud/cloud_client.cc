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
#include <unordered_map>
#include <mutex>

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

class CloudClient {
public:
    CloudClient(EventLoop* loop, const InetAddress& serverAddr, const std::string& serverId)
        : client_(loop, serverAddr, "CloudClient"),
          loop_(loop),
          serverId_(serverId),
          totalMessages_(0),
          emergencyMessages_(0),
          vehicleCount_(0),
          roadsideCount_(0) {
        
        client_.setConnectionCallback(
            std::bind(&CloudClient::onConnection, this, _1));
        client_.setMessageCallback(
            std::bind(&CloudClient::onMessage, this, _1, _2, _3));
        
        // 设置重试连接
        client_.enableRetry();
    }

    void connect() {
        client_.connect();
    }

    void disconnect() {
        client_.disconnect();
    }

    void sendCommand(const std::string& targetId, const std::string& command, MessagePriority priority = MEDIUM) {
        if (connection_ && connection_->connected()) {
            MessageHeader header;
            memset(&header, 0, sizeof(header));
            
            header.version = 0x01;
            header.priority = priority;
            header.terminalType = CLOUD;
            strncpy(header.sourceId, serverId_.c_str(), sizeof(header.sourceId) - 1);
            strncpy(header.targetId, targetId.c_str(), sizeof(header.targetId) - 1);
            header.bodyLength = static_cast<uint32_t>(command.size());
            
            Buffer buf;
            buf.append(reinterpret_cast<const char*>(&header), sizeof(header));
            buf.append(command);
            
            connection_->send(&buf);
            
            const char* priorityStr[] = {"", "EMERGENCY", "HIGH", "MEDIUM", "LOW"};
            LOG_INFO << "Cloud " << serverId_ << " sent " << priorityStr[priority] 
                     << " command to " << targetId << ": " << command;
        }
    }

    void sendBroadcast(const std::string& message, MessagePriority priority = LOW) {
        sendCommand("BROADCAST", message, priority);
    }

    void sendVehicleCommand(const std::string& vehicleId, const std::string& command) {
        sendCommand(vehicleId, command, HIGH);
    }

    void printStatistics() {
        std::lock_guard<std::mutex> lock(mutex_);
        
        LOG_INFO << "=== Cloud Server Statistics ===";
        LOG_INFO << "Total messages received: " << totalMessages_;
        LOG_INFO << "Emergency messages: " << emergencyMessages_;
        LOG_INFO << "Connected vehicles: " << vehicleCount_;
        LOG_INFO << "Connected roadside devices: " << roadsideCount_;
        LOG_INFO << "Active vehicles: " << activeVehicles_.size();
        LOG_INFO << "Active roadside: " << activeRoadside_.size();
        LOG_INFO << "=============================";
    }

private:
    void onConnection(const TcpConnectionPtr& conn) {
        LOG_INFO << "CloudClient - " << conn->peerAddress().toIpPort() << " is "
                 << (conn->connected() ? "UP" : "DOWN");

        if (conn->connected()) {
            connection_ = conn;
            
            // 发送初始注册信息
            char initMsg[100];
            snprintf(initMsg, sizeof(initMsg),
                     "{\"id\":\"%s\",\"type\":\"cloud_server\",\"role\":\"central_server\"}",
                     serverId_.c_str());
            
            MessageHeader header;
            memset(&header, 0, sizeof(header));
            header.version = 0x01;
            header.priority = HIGH;
            header.terminalType = CLOUD;
            strncpy(header.sourceId, serverId_.c_str(), sizeof(header.sourceId) - 1);
            strncpy(header.targetId, "PROXY_SERVER", sizeof(header.targetId) - 1);
            header.bodyLength = static_cast<uint32_t>(strlen(initMsg));
            
            Buffer buf;
            buf.append(reinterpret_cast<const char*>(&header), sizeof(header));
            buf.append(initMsg);
            conn->send(&buf);
            
            LOG_INFO << "Cloud server " << serverId_ << " connected and registered";
            
            // 启动统计打印线程
            statsThread_ = std::thread(&CloudClient::statsPrintLoop, this);
        } else {
            connection_.reset();
            if (statsThread_.joinable()) {
                statsThread_.join();
            }
        }
    }

    void onMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp receiveTime) {
        std::string msg = buf->retrieveAllAsString();
        
        // 解析消息头
        if (msg.size() < sizeof(MessageHeader)) {
            LOG_WARN << "Invalid message: too short";
            return;
        }
        
        const MessageHeader* header = reinterpret_cast<const MessageHeader*>(msg.data());
        std::string sourceId(header->sourceId, sizeof(header->sourceId));
        std::string targetId(header->targetId, sizeof(header->targetId));
        std::string body = msg.substr(sizeof(MessageHeader), header->bodyLength);
        
        // 更新统计信息
        { 
            std::lock_guard<std::mutex> lock(mutex_);
            totalMessages_++;
            
            if (header->priority == EMERGENCY) {
                emergencyMessages_++;
            }
            
            // 跟踪活跃终端
            if (header->terminalType == VEHICLE) {
                activeVehicles_.insert(sourceId);
            } else if (header->terminalType == ROADSIDE) {
                activeRoadside_.insert(sourceId);
            }
        }
        
        // 处理不同类型的消息
        processMessage(header->terminalType, header->priority, sourceId, body);
    }

    void processMessage(uint8_t terminalType, uint8_t priority, 
                       const std::string& sourceId, const std::string& body) {
        const char* typeStr = "unknown";
        const char* priorityStr = "unknown";
        
        switch (terminalType) {
            case VEHICLE: typeStr = "VEHICLE"; break;
            case ROADSIDE: typeStr = "ROADSIDE"; break;
            case CLOUD: typeStr = "CLOUD"; break;
        }
        
        switch (priority) {
            case EMERGENCY: priorityStr = "EMERGENCY"; break;
            case HIGH: priorityStr = "HIGH"; break;
            case MEDIUM: priorityStr = "MEDIUM"; break;
            case LOW: priorityStr = "LOW"; break;
        }
        
        LOG_INFO << "Cloud received from " << typeStr << " " << sourceId 
                 << " (" << priorityStr << "): " << body;
        
        // 处理紧急消息
        if (priority == EMERGENCY) {
            handleEmergencyMessage(terminalType, sourceId, body);
        }
        // 处理车辆状态更新
        else if (terminalType == VEHICLE) {
            handleVehicleStatus(sourceId, body);
        }
        // 处理路侧设备信息
        else if (terminalType == ROADSIDE) {
            handleRoadsideInfo(sourceId, body);
        }
    }

    void handleEmergencyMessage(uint8_t terminalType, const std::string& sourceId, const std::string& body) {
        LOG_WARN << "*** EMERGENCY ALERT from " << sourceId << ": " << body;
        
        // 这里可以添加紧急消息的处理逻辑
        // 例如：通知相关部门、广播给附近车辆等
        if (terminalType == VEHICLE) {
            std::string alert = "EMERGENCY: Vehicle " + sourceId + " - " + body;
            sendBroadcast(alert, HIGH);
        }
    }

    void handleVehicleStatus(const std::string& vehicleId, const std::string& status) {
        // 更新车辆状态（简化处理）
        std::lock_guard<std::mutex> lock(mutex_);
        vehicleStatus_[vehicleId] = status;
    }

    void handleRoadsideInfo(const std::string& deviceId, const std::string& info) {
        // 更新路侧设备信息（简化处理）
        std::lock_guard<std::mutex> lock(mutex_);
        roadsideInfo_[deviceId] = info;
    }

    void statsPrintLoop() {
        while (connection_ && connection_->connected()) {
            printStatistics();
            std::this_thread::sleep_for(std::chrono::seconds(10));
        }
    }

    TcpClient client_;
    EventLoop* loop_;
    TcpConnectionPtr connection_;
    std::string serverId_;
    
    // 统计信息
    std::mutex mutex_;
    uint64_t totalMessages_;
    uint64_t emergencyMessages_;
    uint32_t vehicleCount_;
    uint32_t roadsideCount_;
    
    // 活跃终端跟踪
    std::unordered_set<std::string> activeVehicles_;
    std::unordered_set<std::string> activeRoadside_;
    
    // 状态存储
    std::unordered_map<std::string, std::string> vehicleStatus_;
    std::unordered_map<std::string, std::string> roadsideInfo_;
    
    std::thread statsThread_;
};

int main(int argc, char* argv[]) {
    // 初始化随机数种子
    srand(time(nullptr));

    if (argc < 2) {
        std::cerr << "Usage: " << argv[0] << " <server_id> [server_ip] [server_port]" << std::endl;
        std::cerr << "Example: " << argv[0] << " CLOUD_CENTER 127.0.0.1 9000" << std::endl;
        return 1;
    }

    std::string serverId = argv[1];
    std::string serverIp = (argc > 2) ? argv[2] : "127.0.0.1";
    uint16_t serverPort = (argc > 3) ? static_cast<uint16_t>(atoi(argv[3])) : 9000;

    LOG_INFO << "Cloud Client Starting - ID: " << serverId;
    LOG_INFO << "Connecting to server: " << serverIp << ":" << serverPort;

    EventLoop loop;
    InetAddress serverAddr(serverIp, serverPort);
    
    CloudClient client(&loop, serverAddr, serverId);
    client.connect();
    
    loop.loop();
    
    return 0;
}
