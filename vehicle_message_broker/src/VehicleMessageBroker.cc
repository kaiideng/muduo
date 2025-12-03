#include "VehicleMessageBroker.h"
#include "muduo/base/Logging.h"
#include "muduo/base/StringPiece.h"
#include "muduo/base/TimeZone.h"
#include "muduo/net/Endian.h"
#include "muduo/net/InetAddress.h"
#include "muduo/net/SocketsOps.h"
#include "muduo/net/Timer.h"
#include <sstream>
#include <fstream>
#include <json/json.h>

using namespace muduo;
using namespace muduo::net;

// PriorityMessageQueue 实现
void PriorityMessageQueue::push(const VehicleMessage& message)
{
    MutexLockGuard lock(mutex_);
    queue_.push(message);
}

bool PriorityMessageQueue::pop(VehicleMessage& message)
{
    MutexLockGuard lock(mutex_);
    if (queue_.empty())
    {
        return false;
    }
    message = queue_.top();
    queue_.pop();
    return true;
}

bool PriorityMessageQueue::empty() const
{
    MutexLockGuard lock(mutex_);
    return queue_.empty();
}

size_t PriorityMessageQueue::size() const
{
    MutexLockGuard lock(mutex_);
    return queue_.size();
}

// VehicleMessageBroker 实现
VehicleMessageBroker::VehicleMessageBroker(EventLoop* loop, const InetAddress& listenAddr, int numThreads)
    : loop_(loop),
      server_(loop, listenAddr, "VehicleMessageBroker"),
      webServer_(loop, InetAddress(9001), "VehicleMessageBrokerWeb"),
      threadPool_("MessageBrokerThreadPool"),
      nextConnId_(1),
      nextMessageId_(1)
{
    // 配置主服务器（处理车载终端连接）
    server_.setConnectionCallback(
        std::bind(&VehicleMessageBroker::onConnection, this, _1));
    server_.setMessageCallback(
        std::bind(&VehicleMessageBroker::onMessage, this, _1, _2, _3));
    server_.setWriteCompleteCallback(
        std::bind(&VehicleMessageBroker::onWriteComplete, this, _1));
    server_.setThreadNum(numThreads);
    
    // 配置Web服务器（处理前端请求）
    webServer_.setConnectionCallback(
        std::bind(&VehicleMessageBroker::onWebConnection, this, _1));
    webServer_.setMessageCallback(
        std::bind(&VehicleMessageBroker::onWebMessage, this, _1, _2, _3));
    webServer_.setThreadNum(2); // Web服务器使用较少的线程
    
    threadPool_.start(numThreads);
}

VehicleMessageBroker::~VehicleMessageBroker()
{
    loop_->cancel(heartbeatTimerId_);
}

void VehicleMessageBroker::start()
{
    LOG_INFO << "Starting VehicleMessageBroker on " << server_.ipPort();
    LOG_INFO << "Starting WebServer on " << webServer_.ipPort();
    
    // 启动心跳定时器，每30秒检查一次终端状态
    heartbeatTimerId_ = loop_->runEvery(30.0, std::bind(&VehicleMessageBroker::onHeartbeatTimer, this));
    
    // 启动服务器
    server_.start();
    webServer_.start();
}

void VehicleMessageBroker::setMessageHandler(MessageHandler handler)
{
    messageHandler_ = std::move(handler);
}

void VehicleMessageBroker::setTerminalStatusChangeHandler(TerminalStatusChangeHandler handler)
{
    terminalStatusChangeHandler_ = std::move(handler);
}

void VehicleMessageBroker::sendMessage(const VehicleMessage& message)
{
    messageQueue_.push(message);
    stats_.totalMessages.increment();
    
    // 根据优先级更新统计信息
    switch (message.priority)
    {
        case MessagePriority::EMERGENCY:
            stats_.emergencyMessages.increment();
            break;
        case MessagePriority::HIGH:
            stats_.highPriorityMessages.increment();
            break;
        case MessagePriority::NORMAL:
            stats_.normalPriorityMessages.increment();
            break;
        case MessagePriority::LOW:
            stats_.lowPriorityMessages.increment();
            break;
    }
    
    // 处理消息路由
    threadPool_.run(std::bind(&VehicleMessageBroker::routeMessage, this, message));
}

void VehicleMessageBroker::broadcastMessage(const VehicleMessage& message, MessagePriority minPriority)
{
    MutexLockGuard lock(terminalsMutex_);
    for (const auto& pair : terminals_)
    {
        if (pair.second.online)
        {
            VehicleMessage broadcastMsg = message;
            broadcastMsg.targetId = pair.first;
            sendMessageToTerminal(pair.first, broadcastMsg);
        }
    }
}

TerminalInfo VehicleMessageBroker::getTerminalInfo(const std::string& terminalId) const
{
    MutexLockGuard lock(terminalsMutex_);
    auto it = terminals_.find(terminalId);
    if (it != terminals_.end())
    {
        return it->second;
    }
    return TerminalInfo();
}

std::vector<std::string> VehicleMessageBroker::getOnlineTerminalIds() const
{
    std::vector<std::string> onlineIds;
    MutexLockGuard lock(terminalsMutex_);
    for (const auto& pair : terminals_)
    {
        if (pair.second.online)
        {
            onlineIds.push_back(pair.first);
        }
    }
    return onlineIds;
}

std::vector<TerminalInfo> VehicleMessageBroker::getAllTerminals() const
{
    std::vector<TerminalInfo> allTerminals;
    MutexLockGuard lock(terminalsMutex_);
    for (const auto& pair : terminals_)
    {
        allTerminals.push_back(pair.second);
    }
    return allTerminals;
}

VehicleMessageBroker::Stats VehicleMessageBroker::getStats() const
{
    return stats_;
}

void VehicleMessageBroker::onConnection(const TcpConnectionPtr& conn)
{
    LOG_INFO << "VehicleMessageBroker - " << conn->peerAddress().toIpPort() << " -> "
             << conn->localAddress().toIpPort() << " is "
             << (conn->connected() ? "UP" : "DOWN");

    if (conn->connected())
    {
        stats_.totalConnections.increment();
        // 为新连接设置上下文
        conn->setContext(std::string());
    }
    else
    {
        unregisterTerminal(conn);
    }
}

void VehicleMessageBroker::onMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp time)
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
            if (parseMessage(data, message))
            {
                message.timestamp = time;
                handleReceivedMessage(conn, message);
            }
            else
            {
                LOG_ERROR << "Failed to parse message from " << conn->peerAddress().toIpPort();
                conn->shutdown();
                return;
            }
        }
        else
        {
            break;
        }
    }
}

void VehicleMessageBroker::onWriteComplete(const TcpConnectionPtr& conn)
{
    LOG_TRACE << "Write complete for connection " << conn->name();
}

void VehicleMessageBroker::onHeartbeatTimer()
{
    LOG_TRACE << "Heartbeat timer triggered";
    Timestamp now = Timestamp::now();
    MutexLockGuard lock(terminalsMutex_);
    
    for (auto it = terminals_.begin(); it != terminals_.end();)
    {
        TerminalInfo& terminal = it->second;
        // 如果超过60秒没有收到心跳，则认为终端离线
        if (terminal.online && now.microSecondsSinceEpoch() - terminal.lastHeartbeat.microSecondsSinceEpoch() > 60 * 1000 * 1000)
        {
            LOG_INFO << "Terminal " << it->first << " is offline due to heartbeat timeout";
            terminal.online = false;
            if (terminalStatusChangeHandler_)
            {
                terminalStatusChangeHandler_(it->first, false);
            }
            stats_.onlineTerminals.decrement();
            ++it;
        }
        else
        {
            ++it;
        }
    }
}

void VehicleMessageBroker::handleReceivedMessage(const TcpConnectionPtr& conn, const VehicleMessage& message)
{
    LOG_TRACE << "Received message: " << message.messageId << " from " << message.sourceId << " to " << message.targetId;
    
    // 处理终端注册
    if (message.content.find("register") != std::string::npos)
    {
        std::string terminalId = message.sourceId;
        registerTerminal(conn, terminalId);
        return;
    }
    
    // 处理心跳消息
    if (message.content.find("heartbeat") != std::string::npos)
    {
        std::string terminalId = message.sourceId;
        updateTerminalHeartbeat(terminalId);
        
        // 解析位置信息
        Json::Reader reader;
        Json::Value root;
        if (reader.parse(message.content, root))
        {
            if (root.isMember("latitude") && root.isMember("longitude"))
            {
                VehiclePosition position;
                position.latitude = root["latitude"].asDouble();
                position.longitude = root["longitude"].asDouble();
                position.altitude = root.isMember("altitude") ? root["altitude"].asInt() : 0;
                position.timestamp = message.timestamp;
                updateTerminalPosition(terminalId, position);
            }
        }
        return;
    }
    
    // 处理普通消息
    if (messageHandler_)
    {
        messageHandler_(message);
    }
    
    // 路由消息
    sendMessage(message);
}

void VehicleMessageBroker::routeMessage(const VehicleMessage& message)
{
    // 如果目标是广播
    if (message.targetId == "broadcast")
    {
        broadcastMessage(message);
        return;
    }
    
    // 单播消息
    sendMessageToTerminal(message.targetId, message);
}

void VehicleMessageBroker::sendMessageToTerminal(const std::string& terminalId, const VehicleMessage& message)
{
    MutexLockGuard lock(terminalsMutex_);
    auto it = terminals_.find(terminalId);
    if (it != terminals_.end() && it->second.online && it->second.connection)
    {
        // 压缩消息
        VehicleMessage compressedMsg = message;
        if (compressMessage(compressedMsg))
        {
            stats_.compressedMessages.increment();
        }
        
        // 序列化消息
        std::string data = serializeMessage(compressedMsg);
        
        // 发送消息
        it->second.connection->send(data);
        
        // 计算消息延迟
        if (message.timestamp.valid())
        {
            int64_t delay = Timestamp::now().microSecondsSinceEpoch() - message.timestamp.microSecondsSinceEpoch();
            stats_.messageDelay.add(delay / 1000); // 转换为毫秒
            stats_.messageDelayCount.increment();
        }
    }
    else
    {
        // 终端离线，存储消息
        LOG_INFO << "Terminal " << terminalId << " is offline, storing message " << message.messageId;
        storeOfflineMessage(terminalId, message);
    }
}

bool VehicleMessageBroker::compressMessage(VehicleMessage& message)
{
    // 如果消息已经压缩过或者内容太短，则不压缩
    if (message.compressed || message.content.size() < 100)
    {
        return false;
    }
    
    Buffer output;
    ZlibOutputStream zlibOutput(&output);
    if (zlibOutput.write(message.content) && zlibOutput.finish())
    {
        message.content = output.retrieveAllAsString();
        message.compressed = true;
        return true;
    }
    else
    {
        LOG_ERROR << "Failed to compress message: " << zlibOutput.zlibErrorMessage();
        return false;
    }
}

bool VehicleMessageBroker::decompressMessage(VehicleMessage& message)
{
    if (!message.compressed)
    {
        return true;
    }
    
    Buffer input;
    input.append(message.content);
    Buffer output;
    ZlibInputStream zlibInput(&output);
    if (zlibInput.write(&input) && zlibInput.finish())
    {
        message.content = output.retrieveAllAsString();
        message.compressed = false;
        return true;
    }
    else
    {
        LOG_ERROR << "Failed to decompress message";
        stats_.decompressionErrors.increment();
        return false;
    }
}

void VehicleMessageBroker::storeOfflineMessage(const std::string& terminalId, const VehicleMessage& message)
{
    MutexLockGuard lock(offlineMessagesMutex_);
    auto& queue = offlineMessages_[terminalId];
    
    // 最多存储100条离线消息
    if (queue.size() >= 100)
    {
        queue.pop();
    }
    
    queue.push(message);
}

void VehicleMessageBroker::补发OfflineMessages(const std::string& terminalId)
{
    MutexLockGuard lock(offlineMessagesMutex_);
    auto it = offlineMessages_.find(terminalId);
    if (it != offlineMessages_.end())
    {
        auto& queue = it->second;
        LOG_INFO << "补发ing " << queue.size() << " offline messages to terminal " << terminalId;
        
        while (!queue.empty())
        {
            VehicleMessage message = queue.front();
            queue.pop();
            sendMessageToTerminal(terminalId, message);
        }
        
        offlineMessages_.erase(it);
}

// Web服务器相关方法
void VehicleMessageBroker::onWebConnection(const TcpConnectionPtr& conn)
{
    LOG_INFO << "WebServer - " << conn->peerAddress().toIpPort() << " -> "
             << conn->localAddress().toIpPort() << " is "
             << (conn->connected() ? "UP" : "DOWN");
}

void VehicleMessageBroker::onWebMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp time)
{
    std::string request = buf->retrieveAllAsString();
    handleWebRequest(conn, request);
}

void VehicleMessageBroker::handleWebRequest(const TcpConnectionPtr& conn, const std::string& request)
{
    // 解析HTTP请求
    size_t pos = request.find("\r\n\r\n");
    if (pos == std::string::npos)
    {
        // 不完整的请求，等待更多数据
        return;
    }
    
    std::string header = request.substr(0, pos);
    std::string body = request.substr(pos + 4);
    
    // 解析请求行
    size_t firstLineEnd = header.find("\r\n");
    if (firstLineEnd == std::string::npos)
    {
        sendWebResponse(conn, 400, "text/plain", "Bad Request");
        return;
    }
    
    std::string firstLine = header.substr(0, firstLineEnd);
    size_t methodEnd = firstLine.find(' ');
    size_t pathEnd = firstLine.find(' ', methodEnd + 1);
    
    if (methodEnd == std::string::npos || pathEnd == std::string::npos)
    {
        sendWebResponse(conn, 400, "text/plain", "Bad Request");
        return;
    }
    
    std::string method = firstLine.substr(0, methodEnd);
    std::string path = firstLine.substr(methodEnd + 1, pathEnd - methodEnd - 1);
    
    // 处理不同的请求路径
    if (path == "/" || path == "/index.html")
    {
        std::string html = getHtmlContent();
        sendWebResponse(conn, 200, "text/html", html);
    }
    else if (path == "/api/stats")
    {
        std::string json = getStatsJson();
        sendWebResponse(conn, 200, "application/json", json);
    }
    else if (path == "/api/terminals")
    {
        std::string json = getTerminalsJson();
        sendWebResponse(conn, 200, "application/json", json);
    }
    else
    {
        sendWebResponse(conn, 404, "text/plain", "Not Found");
    }
}

void VehicleMessageBroker::sendWebResponse(const TcpConnectionPtr& conn, int statusCode, const std::string& contentType, const std::string& content)
{
    std::string statusText;
    switch (statusCode)
    {
        case 200: statusText = "OK";
        break;
        case 400: statusText = "Bad Request";
        break;
        case 404: statusText = "Not Found";
        break;
        case 500: statusText = "Internal Server Error";
        break;
        default: statusText = "Unknown Status";
    }
    
    std::string response;
    response += "HTTP/1.1 " + std::to_string(statusCode) + " " + statusText + "\r\n";
    response += "Content-Type: " + contentType + "; charset=utf-8\r\n";
    response += "Content-Length: " + std::to_string(content.size()) + "\r\n";
    response += "Connection: close\r\n";
    response += "Access-Control-Allow-Origin: *\r\n";
    response += "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n";
    response += "Access-Control-Allow-Headers: Content-Type\r\n";
    response += "\r\n";
    response += content;
    
    conn->send(response);
}

std::string VehicleMessageBroker::getHtmlContent()
{
    // 读取HTML文件内容
    std::string htmlPath = "d:\\trae_project_04\\muduo\\vehicle_message_broker\\web\\index.html";
    std::ifstream file(htmlPath);
    if (!file.is_open())
    {
        LOG_ERROR << "Failed to open HTML file: " << htmlPath;
        return "<html><body><h1>500 Internal Server Error</h1><p>Failed to load HTML file</p></body></html>";
    }
    
    std::string html((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    file.close();
    
    return html;
}

std::string VehicleMessageBroker::getStatsJson() const
{
    Stats stats = getStats();
    Json::Value root;
    
    root["totalConnections"] = static_cast<Json::Int64>(stats.totalConnections.get());
    root["onlineTerminals"] = static_cast<Json::Int64>(stats.onlineTerminals.get());
    root["totalMessages"] = static_cast<Json::Int64>(stats.totalMessages.get());
    root["emergencyMessages"] = static_cast<Json::Int64>(stats.emergencyMessages.get());
    root["highPriorityMessages"] = static_cast<Json::Int64>(stats.highPriorityMessages.get());
    root["normalPriorityMessages"] = static_cast<Json::Int64>(stats.normalPriorityMessages.get());
    root["lowPriorityMessages"] = static_cast<Json::Int64>(stats.lowPriorityMessages.get());
    root["compressedMessages"] = static_cast<Json::Int64>(stats.compressedMessages.get());
    root["decompressionErrors"] = static_cast<Json::Int64>(stats.decompressionErrors.get());
    
    // 计算平均延迟
    int64_t delayCount = stats.messageDelayCount.get();
    if (delayCount > 0)
    {
        root["avgDelay"] = static_cast<double>(stats.messageDelay.get()) / delayCount;
    }
    else
    {
        root["avgDelay"] = 0.0;
    }
    
    Json::FastWriter writer;
    return writer.write(root);
}

std::string VehicleMessageBroker::getTerminalsJson() const
{
    std::vector<TerminalInfo> terminals = getAllTerminals();
    Json::Value root(Json::arrayValue);
    
    for (const auto& terminal : terminals)
    {
        Json::Value terminalJson;
        terminalJson["terminalId"] = terminal.terminalId;
        terminalJson["online"] = terminal.online;
        terminalJson["lastHeartbeat"] = terminal.lastHeartbeat.microSecondsSinceEpoch() / 1000;
        
        // 添加位置信息
        Json::Value positionJson;
        positionJson["latitude"] = terminal.position.latitude;
        positionJson["longitude"] = terminal.position.longitude;
        positionJson["altitude"] = terminal.position.altitude;
        positionJson["timestamp"] = terminal.position.timestamp.microSecondsSinceEpoch() / 1000;
        terminalJson["position"] = positionJson;
        
        root.append(terminalJson);
    }
    
    Json::FastWriter writer;
    return writer.write(root);
}
}

bool VehicleMessageBroker::parseMessage(const std::string& data, VehicleMessage& message)
{
    Json::Reader reader;
    Json::Value root;
    if (!reader.parse(data, root))
    {
        LOG_ERROR << "Failed to parse JSON message: " << reader.getFormattedErrorMessages();
        return false;
    }
    
    try
    {
        if (root.isMember("messageId"))
            message.messageId = root["messageId"].asString();
        else
            message.messageId = "msg_" + std::to_string(nextMessageId_.incrementAndGet());
            
        if (root.isMember("sourceId"))
            message.sourceId = root["sourceId"].asString();
        else
            return false;
            
        if (root.isMember("targetId"))
            message.targetId = root["targetId"].asString();
        else
            return false;
            
        if (root.isMember("priority"))
            message.priority = static_cast<MessagePriority>(root["priority"].asInt());
        else
            message.priority = MessagePriority::NORMAL;
            
        if (root.isMember("content"))
            message.content = root["content"].asString();
        else
            return false;
            
        if (root.isMember("compressed"))
            message.compressed = root["compressed"].asBool();
        else
            message.compressed = false;
            
        // 解压消息
        if (message.compressed)
        {
            if (!decompressMessage(message))
            {
                return false;
            }
        }
        
        return true;
    }
    catch (const std::exception& e)
    {
        LOG_ERROR << "Failed to parse message: " << e.what();
        return false;
    }
}

std::string VehicleMessageBroker::serializeMessage(const VehicleMessage& message)
{
    Json::Value root;
    root["messageId"] = message.messageId;
    root["sourceId"] = message.sourceId;
    root["targetId"] = message.targetId;
    root["priority"] = static_cast<int>(message.priority);
    root["content"] = message.content;
    root["compressed"] = message.compressed;
    root["timestamp"] = message.timestamp.microSecondsSinceEpoch();
    
    Json::FastWriter writer;
    std::string data = writer.write(root);
    
    // 添加消息长度前缀
    int32_t len = static_cast<int32_t>(data.size());
    Buffer buf;
    buf.appendInt32(len);
    buf.append(data);
    
    return buf.retrieveAllAsString();
}

std::string VehicleMessageBroker::getTerminalId(const TcpConnectionPtr& conn)
{
    return boost::any_cast<std::string>(conn->getContext());
}

void VehicleMessageBroker::registerTerminal(const TcpConnectionPtr& conn, const std::string& terminalId)
{
    MutexLockGuard lock(terminalsMutex_);
    
    // 检查终端是否已经注册
    auto it = terminals_.find(terminalId);
    if (it != terminals_.end())
    {
        LOG_INFO << "Terminal " << terminalId << " is already registered, updating connection";
        // 如果终端已经在线，则先注销旧连接
        if (it->second.online)
        {
            if (terminalStatusChangeHandler_)
            {
                terminalStatusChangeHandler_(terminalId, false);
            }
            stats_.onlineTerminals.decrement();
        }
    }
    
    // 更新终端信息
    TerminalInfo terminal;
    terminal.terminalId = terminalId;
    terminal.connection = conn;
    terminal.lastHeartbeat = Timestamp::now();
    terminal.online = true;
    terminals_[terminalId] = terminal;
    connToTerminalId_[conn] = terminalId;
    
    // 更新连接上下文
    conn->setContext(terminalId);
    
    LOG_INFO << "Terminal " << terminalId << " registered successfully";
    
    // 通知终端状态变化
    if (terminalStatusChangeHandler_)
    {
        terminalStatusChangeHandler_(terminalId, true);
    }
    
    stats_.onlineTerminals.increment();
    
    // 补发离线消息
    补发OfflineMessages(terminalId);
}

void VehicleMessageBroker::unregisterTerminal(const TcpConnectionPtr& conn)
{
    MutexLockGuard lock(terminalsMutex_);
    auto it = connToTerminalId_.find(conn);
    if (it != connToTerminalId_.end())
    {
        std::string terminalId = it->second;
        LOG_INFO << "Unregistering terminal " << terminalId;
        
        auto terminalIt = terminals_.find(terminalId);
        if (terminalIt != terminals_.end() && terminalIt->second.online)
        {
            terminalIt->second.online = false;
            terminalIt->second.connection.reset();
            
            if (terminalStatusChangeHandler_)
            {
                terminalStatusChangeHandler_(terminalId, false);
            }
            
            stats_.onlineTerminals.decrement();
        }
        
        connToTerminalId_.erase(it);
    }
}

bool VehicleMessageBroker::isTerminalOnline(const std::string& terminalId) const
{
    MutexLockGuard lock(terminalsMutex_);
    auto it = terminals_.find(terminalId);
    return it != terminals_.end() && it->second.online;
}

void VehicleMessageBroker::updateTerminalHeartbeat(const std::string& terminalId)
{
    MutexLockGuard lock(terminalsMutex_);
    auto it = terminals_.find(terminalId);
    if (it != terminals_.end())
    {
        it->second.lastHeartbeat = Timestamp::now();
        
        // 如果终端之前离线，现在收到心跳，则标记为在线
        if (!it->second.online)
        {
            it->second.online = true;
            if (terminalStatusChangeHandler_)
            {
                terminalStatusChangeHandler_(terminalId, true);
            }
            stats_.onlineTerminals.increment();
            
            // 补发离线消息
            补发OfflineMessages(terminalId);
        }
    }
}

void VehicleMessageBroker::updateTerminalPosition(const std::string& terminalId, const VehiclePosition& position)
{
    MutexLockGuard lock(terminalsMutex_);
    auto it = terminals_.find(terminalId);
    if (it != terminals_.end())
    {
        it->second.position = position;
    }
}
