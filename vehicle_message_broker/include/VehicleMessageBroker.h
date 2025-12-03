#pragma once

#include <muduo/net/TcpServer.h>
#include <muduo/net/TcpConnection.h>
#include <muduo/net/EventLoop.h>
#include <muduo/base/Atomic.h>
#include <muduo/base/Mutex.h>
#include <muduo/base/ThreadPool.h>
#include <muduo/net/ZlibStream.h>
#include <muduo/net/Buffer.h>
#include <map>
#include <set>
#include <queue>
#include <vector>
#include <string>
#include <memory>
#include <functional>
#include <json/json.h>

namespace muduo
{
namespace net
{

// 消息优先级枚举
enum class MessagePriority
{
    LOW = 0,
    NORMAL = 1,
    HIGH = 2,
    EMERGENCY = 3
};

// 车辆位置信息
struct VehiclePosition
{
    double latitude;  // 纬度
    double longitude; // 经度
    int32_t altitude; // 海拔高度
    Timestamp timestamp; // 时间戳
};

// 终端信息
struct TerminalInfo
{
    std::string terminalId; // 终端ID
    TcpConnectionPtr connection; // 连接指针
    VehiclePosition position; // 当前位置
    Timestamp lastHeartbeat; // 最后心跳时间
    bool online; // 在线状态
};

// 消息结构
struct VehicleMessage
{
    std::string messageId; // 消息ID
    std::string sourceId; // 源ID
    std::string targetId; // 目标ID
    MessagePriority priority; // 优先级
    std::string content; // 消息内容
    Timestamp timestamp; // 时间戳
    bool compressed; // 是否压缩
};

// 消息队列（按优先级排序）
class PriorityMessageQueue
{
private:
    struct MessageCompare
    {
        bool operator()(const VehicleMessage& lhs, const VehicleMessage& rhs) const
        {
            // 优先级高的消息先出队
            if (lhs.priority != rhs.priority)
            {
                return lhs.priority < rhs.priority;
            }
            // 优先级相同则时间戳早的先出队
            return lhs.timestamp > rhs.timestamp;
        }
    };

public:
    PriorityMessageQueue() = default;
    ~PriorityMessageQueue() = default;

    // 添加消息
    void push(const VehicleMessage& message);
    // 获取并移除队首消息
    bool pop(VehicleMessage& message);
    // 检查队列是否为空
    bool empty() const;
    // 获取队列大小
    size_t size() const;

private:
    mutable MutexLock mutex_;
    std::priority_queue<VehicleMessage, std::vector<VehicleMessage>, MessageCompare> queue_;
};

// 消息代理类
class VehicleMessageBroker : noncopyable
{
public:
    typedef std::function<void(const VehicleMessage&)> MessageHandler;
    typedef std::function<void(const std::string&, bool)> TerminalStatusChangeHandler;

    VehicleMessageBroker(EventLoop* loop, const InetAddress& listenAddr, int numThreads = 4);
    ~VehicleMessageBroker();

    // 启动消息代理
    void start();

    // 设置消息处理回调
    void setMessageHandler(MessageHandler handler);
    // 设置终端状态变化回调
    void setTerminalStatusChangeHandler(TerminalStatusChangeHandler handler);

    // 发送消息
    void sendMessage(const VehicleMessage& message);
    // 广播消息
    void broadcastMessage(const VehicleMessage& message, MessagePriority minPriority = MessagePriority::LOW);

    // 获取终端信息
    TerminalInfo getTerminalInfo(const std::string& terminalId) const;
    // 获取所有在线终端ID
    std::vector<std::string> getOnlineTerminalIds() const;
    // 获取所有终端信息
    std::vector<TerminalInfo> getAllTerminals() const;

    // 获取统计信息
    struct Stats
    {
        AtomicInt64 totalConnections; // 总连接数
        AtomicInt64 onlineTerminals; // 在线终端数
        AtomicInt64 totalMessages; // 总消息数
        AtomicInt64 emergencyMessages; // 紧急消息数
        AtomicInt64 highPriorityMessages; // 高优先级消息数
        AtomicInt64 normalPriorityMessages; // 普通消息数
        AtomicInt64 lowPriorityMessages; // 低优先级消息数
        AtomicInt64 compressedMessages; // 压缩消息数
        AtomicInt64 decompressionErrors; // 解压错误数
        AtomicInt64 messageDelay; // 消息延迟总和（毫秒）
        AtomicInt64 messageDelayCount; // 消息延迟计数
    };

    Stats getStats() const;

private:
    // 连接回调
    void onConnection(const TcpConnectionPtr& conn);
    // 消息回调
    void onMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp time);
    // 写完成回调
    void onWriteComplete(const TcpConnectionPtr& conn);
    // 心跳定时器回调
    void onHeartbeatTimer();

    // 处理接收到的消息
    void handleReceivedMessage(const TcpConnectionPtr& conn, const VehicleMessage& message);
    // 路由消息
    void routeMessage(const VehicleMessage& message);
    // 发送消息到终端
    void sendMessageToTerminal(const std::string& terminalId, const VehicleMessage& message);
    // 压缩消息
    bool compressMessage(VehicleMessage& message);
    // 解压消息
    bool decompressMessage(VehicleMessage& message);
    // 存储离线消息
    void storeOfflineMessage(const std::string& terminalId, const VehicleMessage& message);
    // 补发离线消息
    void补发OfflineMessages(const std::string& terminalId);

    // 解析消息
    bool parseMessage(const std::string& data, VehicleMessage& message);
    // 序列化消息
    std::string serializeMessage(const VehicleMessage& message);

    // 获取终端ID
    std::string getTerminalId(const TcpConnectionPtr& conn);
    // 注册终端
    void registerTerminal(const TcpConnectionPtr& conn, const std::string& terminalId);
    // 注销终端
    void unregisterTerminal(const TcpConnectionPtr& conn);
    // 检查终端是否在线
    bool isTerminalOnline(const std::string& terminalId) const;
    // 更新终端心跳
    void updateTerminalHeartbeat(const std::string& terminalId);
    // 更新终端位置
    void updateTerminalPosition(const std::string& terminalId, const VehiclePosition& position);

private:
    EventLoop* loop_;
    TcpServer server_; // 主服务器（处理车载终端连接）
    TcpServer webServer_; // Web服务器（处理前端请求）
    ThreadPool threadPool_;
    AtomicInt64 nextConnId_;

    // 终端信息映射
    mutable MutexLock terminalsMutex_;
    std::map<std::string, TerminalInfo> terminals_;
    std::map<TcpConnectionPtr, std::string, std::owner_less<TcpConnectionPtr>> connToTerminalId_;

    // 消息队列
    PriorityMessageQueue messageQueue_;

    // 离线消息存储
    mutable MutexLock offlineMessagesMutex_;
    std::map<std::string, std::queue<VehicleMessage>> offlineMessages_;

    // 回调函数
    MessageHandler messageHandler_;
    TerminalStatusChangeHandler terminalStatusChangeHandler_;

    // 统计信息
    Stats stats_;

    // 心跳定时器ID
    TimerId heartbeatTimerId_;

    // 消息ID计数器
    AtomicInt64 nextMessageId_;

    // Web服务器相关方法
    void onWebConnection(const TcpConnectionPtr& conn);
    void onWebMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp time);
    void handleWebRequest(const TcpConnectionPtr& conn, const std::string& request);
    void sendWebResponse(const TcpConnectionPtr& conn, int statusCode, const std::string& contentType, const std::string& content);
    std::string getHtmlContent();
    std::string getStatsJson() const;
    std::string getTerminalsJson() const;
};

} // namespace net
} // namespace muduo
