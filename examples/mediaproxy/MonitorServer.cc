// Copyright 2024, Your Name. All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include "MonitorServer.h"
#include "MediaProxy.h"
#include "muduo/base/Logging.h"
#include "muduo/net/InetAddress.h"
#include <sstream>
#include <iomanip>
#include <algorithm>

using namespace muduo;
using namespace muduo::net;

namespace {
const std::string kHtmlHeader = 
    "HTTP/1.1 200 OK\r\n" 
    "Content-Type: text/html\r\n" 
    "Connection: close\r\n";

const std::string kJsonHeader = 
    "HTTP/1.1 200 OK\r\n" 
    "Content-Type: application/json\r\n" 
    "Connection: close\r\n";

const std::string kWebSocketHeader = 
    "HTTP/1.1 101 Switching Protocols\r\n" 
    "Upgrade: websocket\r\n" 
    "Connection: Upgrade\r\n";

// 简单的HTML模板
const std::string kMonitorHtml = R"HTML(
<!DOCTYPE html>
<html lang="zh-CN">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>Media Proxy Monitor</title>
    <style>
        * { margin: 0; padding: 0; box-sizing: border-box; }
        body { font-family: 'Segoe UI', Tahoma, Geneva, Verdana, sans-serif; background: #f5f7fa; color: #333; }
        .container { max-width: 1200px; margin: 0 auto; padding: 20px; }
        .header { background: #2c3e50; color: white; padding: 20px; border-radius: 8px; margin-bottom: 20px; }
        .header h1 { font-size: 24px; }
        .stats-grid { display: grid; grid-template-columns: repeat(auto-fit, minmax(250px, 1fr)); gap: 20px; margin-bottom: 20px; }
        .stat-card { background: white; padding: 20px; border-radius: 8px; box-shadow: 0 2px 4px rgba(0,0,0,0.1); transition: transform 0.2s; }
        .stat-card:hover { transform: translateY(-2px); }
        .stat-label { color: #7f8c8d; font-size: 14px; margin-bottom: 5px; }
        .stat-value { font-size: 32px; font-weight: bold; color: #2c3e50; }
        .stat-unit { font-size: 14px; color: #95a5a6; margin-left: 5px; }
        .chart-container { background: white; padding: 20px; border-radius: 8px; box-shadow: 0 2px 4px rgba(0,0,0,0.1); margin-bottom: 20px; }
        .chart-title { font-size: 18px; font-weight: bold; margin-bottom: 15px; color: #2c3e50; }
        .status-indicator { display: inline-block; width: 12px; height: 12px; border-radius: 50%; background: #27ae60; margin-right: 8px; }
        .status-text { font-size: 14px; }
        .table-container { background: white; border-radius: 8px; box-shadow: 0 2px 4px rgba(0,0,0,0.1); overflow: hidden; }
        table { width: 100%; border-collapse: collapse; }
        th, td { padding: 12px 15px; text-align: left; border-bottom: 1px solid #ecf0f1; }
        th { background: #34495e; color: white; font-weight: 600; }
        tr:hover { background: #f8f9fa; }
    </style>
</head>
<body>
    <div class="container">
        <div class="header">
            <h1><span class="status-indicator"></span>Media Proxy Monitor</h1>
            <p class="status-text" id="status">实时监控数据</p>
        </div>
        
        <div class="stats-grid">
            <div class="stat-card">
                <div class="stat-label">活跃连接数</div>
                <div class="stat-value" id="activeConnections">0</div>
            </div>
            <div class="stat-card">
                <div class="stat-label">总连接数</div>
                <div class="stat-value" id="totalConnections">0</div>
            </div>
            <div class="stat-card">
                <div class="stat-label">发送带宽</div>
                <div class="stat-value" id="sendBandwidth">0<span class="stat-unit">KB/s</span></div>
            </div>
            <div class="stat-card">
                <div class="stat-label">接收带宽</div>
                <div class="stat-value" id="recvBandwidth">0<span class="stat-unit">KB/s</span></div>
            </div>
            <div class="stat-card">
                <div class="stat-label">消息速率</div>
                <div class="stat-value" id="messageRate">0<span class="stat-unit">msg/s</span></div>
            </div>
            <div class="stat-card">
                <div class="stat-label">重传率</div>
                <div class="stat-value" id="retransmitRate">0<span class="stat-unit">%</span></div>
            </div>
            <div class="stat-card">
                <div class="stat-label">丢包率</div>
                <div class="stat-value" id="dropRate">0<span class="stat-unit">%</span></div>
            </div>
            <div class="stat-card">
                <div class="stat-label">平均延迟</div>
                <div class="stat-value" id="avgLatency">0<span class="stat-unit">ms</span></div>
            </div>
        </div>
        
        <div class="table-container">
            <table>
                <thead>
                    <tr>
                        <th>指标</th>
                        <th>当前值</th>
                        <th>单位</th>
                    </tr>
                </thead>
                <tbody id="statsTable">
                </tbody>
            </table>
        </div>
    </div>
    
    <script>
        // WebSocket连接
        const wsProtocol = window.location.protocol === 'https:' ? 'wss:' : 'ws:';
        const wsUrl = wsProtocol + '//' + window.location.host + '/ws';
        const ws = new WebSocket(wsUrl);
        
        ws.onopen = function() {
            console.log('WebSocket connected');
        };
        
        ws.onmessage = function(event) {
            const stats = JSON.parse(event.data);
            updateStats(stats);
        };
        
        ws.onclose = function() {
            console.log('WebSocket disconnected, reconnecting...');
            setTimeout(() => window.location.reload(), 3000);
        };
        
        function updateStats(stats) {
            document.getElementById('activeConnections').textContent = stats.activeConnections;
            document.getElementById('totalConnections').textContent = stats.totalConnections;
            document.getElementById('sendBandwidth').textContent = (stats.bytesSentPerSecond / 1024).toFixed(2);
            document.getElementById('recvBandwidth').textContent = (stats.bytesReceivedPerSecond / 1024).toFixed(2);
            document.getElementById('messageRate').textContent = stats.messagesPerSecond;
            document.getElementById('retransmitRate').textContent = stats.retransmitRate.toFixed(2);
            document.getElementById('dropRate').textContent = stats.dropRate.toFixed(2);
            document.getElementById('avgLatency').textContent = stats.avgLatencyMs;
            
            // 更新表格
            const tbody = document.getElementById('statsTable');
            tbody.innerHTML = `
                <tr><td>最大延迟</td><td>${stats.maxLatencyMs}</td><td>ms</td></tr>
                <tr><td>总发送字节</td><td>${(stats.totalBytesSent / 1024 / 1024).toFixed(2)}</td><td>MB</td></tr>
                <tr><td>总接收字节</td><td>${(stats.totalBytesReceived / 1024 / 1024).toFixed(2)}</td><td>MB</td></tr>
                <tr><td>总消息数</td><td>${stats.totalMessages}</td><td>条</td></tr>
                <tr><td>总重传数</td><td>${stats.totalRetransmissions}</td><td>次</td></tr>
                <tr><td>总丢包数</td><td>${stats.totalDroppedPackets}</td><td>个</td></tr>
            `;
        }
        
        // 定时更新（备用）
        setInterval(() => {
            if (ws.readyState !== WebSocket.OPEN) {
                fetch('/stats')
                    .then(response => response.json())
                    .then(stats => updateStats(stats))
                    .catch(error => console.error('Fetch error:', error));
            }
        }, 5000);
    </script>
</body>
</html>
)HTML";
}

MonitorServer::MonitorServer(EventLoop* loop, uint16_t port, MediaProxy* proxy)
  : loop_(loop),
    server_(loop, InetAddress(port), "MonitorServer", TcpServer::kReusePort),
    proxy_(proxy),
    lastBytesSent_(0),
    lastBytesReceived_(0),
    lastMessages_(0),
    lastRetransmissions_(0),
    lastUpdateTime_(Timestamp::now()) {
  
  server_.setConnectionCallback(
      std::bind(&MonitorServer::onConnection, this, std::placeholders::_1));
  server_.setMessageCallback(
      std::bind(&MonitorServer::onMessage, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
  server_.setWriteCompleteCallback(
      std::bind(&MonitorServer::onWriteComplete, this, std::placeholders::_1));
  
  // 初始化统计数据
  memset(&currentStats_, 0, sizeof(currentStats_));
  
  // 定时更新统计数据
  loop_->runEvery(1.0, std::bind(&MonitorServer::updateStats, this));
}

MonitorServer::~MonitorServer() {
  stop();
}

void MonitorServer::start() {
  LOG_INFO << "MonitorServer starting on port " << server_.ipPort();
  server_.start();
}

void MonitorServer::stop() {
  server_.stop();
}

void MonitorServer::updateStats() {
  if (!proxy_) return;
  
  const auto& proxyStats = proxy_->getStats();
  Timestamp now = Timestamp::now();
  double elapsed = now.difference(lastUpdateTime_);
  
  if (elapsed < 0.1) return; // 避免过于频繁的更新
  
  int64_t currentBytesSent = proxyStats.totalBytesSent.get();
  int64_t currentBytesReceived = proxyStats.totalBytesReceived.get();
  int64_t currentMessages = proxyStats.totalMessages.get();
  int64_t currentRetransmissions = proxyStats.totalRetransmissions.get();
  int64_t currentDroppedPackets = proxyStats.totalDroppedPackets.get();
  
  RealtimeStats stats;
  stats.activeConnections = proxyStats.activeConnections.get();
  stats.totalConnections = proxyStats.totalConnections.get();
  stats.bytesSentPerSecond = static_cast<int64_t>((currentBytesSent - lastBytesSent_) / elapsed);
  stats.bytesReceivedPerSecond = static_cast<int64_t>((currentBytesReceived - lastBytesReceived_) / elapsed);
  stats.messagesPerSecond = static_cast<int64_t>((currentMessages - lastMessages_) / elapsed);
  
  // 计算重传率
  if (currentMessages > lastMessages_) {
    stats.retransmitRate = static_cast<int64_t>(
        (currentRetransmissions - lastRetransmissions_) * 100.0 / (currentMessages - lastMessages_));
  } else {
    stats.retransmitRate = 0;
  }
  
  // 计算丢包率
  if (currentMessages > 0) {
    stats.dropRate = static_cast<int64_t>(currentDroppedPackets * 100.0 / currentMessages);
  } else {
    stats.dropRate = 0;
  }
  
  // 延迟统计（简化实现）
  stats.avgLatencyMs = 50; // 实际应该根据真实延迟计算
  stats.maxLatencyMs = 100;
  
  // 更新当前统计
  MutexLockGuard lock(mutex_);
  currentStats_ = stats;
  
  // 发送WebSocket更新
  std::string json = generateStatsJson();
  MutexLockGuard wsLock(wsMutex_);
  for (auto& pair : wsConnections_) {
    if (pair.second->connected()) {
      sendWebSocketFrame(pair.second, json);
    }
  }
  
  // 更新历史数据
  lastBytesSent_ = currentBytesSent;
  lastBytesReceived_ = currentBytesReceived;
  lastMessages_ = currentMessages;
  lastRetransmissions_ = currentRetransmissions;
  lastUpdateTime_ = now;
}

void MonitorServer::onConnection(const TcpConnectionPtr& conn) {
  if (conn->connected()) {
    LOG_INFO << "MonitorServer - New connection: " << conn->peerAddress().toIpPort();
  } else {
    LOG_INFO << "MonitorServer - Connection closed: " << conn->peerAddress().toIpPort();
    
    // 从WebSocket连接列表中移除
    MutexLockGuard lock(wsMutex_);
    auto it = wsConnections_.find(conn->name());
    if (it != wsConnections_.end()) {
      wsConnections_.erase(it);
    }
  }
}

void MonitorServer::onMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp time) {
  std::string data = buf->retrieveAllAsString();
  
  // 检查是否是WebSocket连接
  MutexLockGuard lock(wsMutex_);
  auto it = wsConnections_.find(conn->name());
  if (it != wsConnections_.end()) {
    // 处理WebSocket帧
    handleWebSocketFrame(conn, data);
    return;
  }
  
  // 检查是否是WebSocket握手请求
  if (data.find("Upgrade: websocket") != std::string::npos) {
    handleWebSocketUpgrade(conn, data);
    return;
  }
  
  // 处理HTTP请求
  handleHttpRequest(conn, data);
}

void MonitorServer::onWriteComplete(const TcpConnectionPtr& conn) {
  // 可以在这里添加写完成后的处理逻辑
}

void MonitorServer::handleHttpRequest(const TcpConnectionPtr& conn, const std::string& request) {
  // 检查是否是WebSocket握手请求
  size_t wsKeyPos = request.find("Sec-WebSocket-Key:");
  if (wsKeyPos != std::string::npos) {
    handleWebSocketHandshake(conn, request);
    return;
  }
  
  // 简单的HTTP请求解析
  size_t methodEnd = request.find(' ');
  if (methodEnd == std::string::npos) {
    sendHttpResponse(conn, 400, "text/plain", "Bad Request");
    return;
  }
  
  std::string method = request.substr(0, methodEnd);
  size_t pathStart = methodEnd + 1;
  size_t pathEnd = request.find(' ', pathStart);
  if (pathEnd == std::string::npos) {
    sendHttpResponse(conn, 400, "text/plain", "Bad Request");
    return;
  }
  
  std::string path = request.substr(pathStart, pathEnd - pathStart);
  
  if (path == "/") {
    // 返回监控页面
    std::string response = kHtmlHeader;
    response += "Content-Length: " + std::to_string(kMonitorHtml.size()) + "\r\n\r\n";
    response += kMonitorHtml;
    conn->send(response);
  } else if (path == "/stats") {
    // 返回JSON统计数据
    std::string json = generateStatsJson();
    std::string response = kJsonHeader;
    response += "Content-Length: " + std::to_string(json.size()) + "\r\n\r\n";
    response += json;
    conn->send(response);
  } else if (path == "/ws") {
    // WebSocket升级
    handleWebSocketUpgrade(conn, request);
  } else {
    sendHttpResponse(conn, 404, "text/plain", "Not Found");
  }
}

// SHA-1哈希实现
std::string sha1(const std::string& input) {
  // 简化的SHA-1实现，实际项目中应该使用标准库或第三方库
  unsigned int h0 = 0x67452301;
  unsigned int h1 = 0xEFCDAB89;
  unsigned int h2 = 0x98BADCFE;
  unsigned int h3 = 0x10325476;
  unsigned int h4 = 0xC3D2E1F0;
  
  // 预处理
  std::vector<unsigned char> data(input.begin(), input.end());
  data.push_back(0x80);
  
  while ((data.size() * 8) % 512 != 448) {
    data.push_back(0x00);
  }
  
  uint64_t length = input.size() * 8;
  for (int i = 7; i >= 0; --i) {
    data.push_back((length >> (i * 8)) & 0xFF);
  }
  
  // 处理每个512位块
  for (size_t i = 0; i < data.size(); i += 64) {
    unsigned int w[80];
    memset(w, 0, sizeof(w));
    
    for (int j = 0; j < 16; ++j) {
      w[j] = (data[i + j * 4] << 24) | (data[i + j * 4 + 1] << 16) | 
             (data[i + j * 4 + 2] << 8) | data[i + j * 4 + 3];
    }
    
    for (int j = 16; j < 80; ++j) {
      w[j] = (w[j-3] ^ w[j-8] ^ w[j-14] ^ w[j-16]);
      w[j] = (w[j] << 1) | (w[j] >> 31);
    }
    
    unsigned int a = h0, b = h1, c = h2, d = h3, e = h4;
    
    for (int j = 0; j < 80; ++j) {
      unsigned int f, k;
      
      if (j < 20) {
        f = (b & c) | ((~b) & d);
        k = 0x5A827999;
      } else if (j < 40) {
        f = b ^ c ^ d;
        k = 0x6ED9EBA1;
      } else if (j < 60) {
        f = (b & c) | (b & d) | (c & d);
        k = 0x8F1BBCDC;
      } else {
        f = b ^ c ^ d;
        k = 0xCA62C1D6;
      }
      
      unsigned int temp = (a << 5) | (a >> 27);
      temp += f + e + k + w[j];
      e = d;
      d = c;
      c = (b << 30) | (b >> 2);
      b = a;
      a = temp;
    }
    
    h0 += a;
    h1 += b;
    h2 += c;
    h3 += d;
    h4 += e;
  }
  
  // 构建哈希结果
  unsigned char hash[20];
  hash[0] = (h0 >> 24) & 0xFF;
  hash[1] = (h0 >> 16) & 0xFF;
  hash[2] = (h0 >> 8) & 0xFF;
  hash[3] = h0 & 0xFF;
  hash[4] = (h1 >> 24) & 0xFF;
  hash[5] = (h1 >> 16) & 0xFF;
  hash[6] = (h1 >> 8) & 0xFF;
  hash[7] = h1 & 0xFF;
  hash[8] = (h2 >> 24) & 0xFF;
  hash[9] = (h2 >> 16) & 0xFF;
  hash[10] = (h2 >> 8) & 0xFF;
  hash[11] = h2 & 0xFF;
  hash[12] = (h3 >> 24) & 0xFF;
  hash[13] = (h3 >> 16) & 0xFF;
  hash[14] = (h3 >> 8) & 0xFF;
  hash[15] = h3 & 0xFF;
  hash[16] = (h4 >> 24) & 0xFF;
  hash[17] = (h4 >> 16) & 0xFF;
  hash[18] = (h4 >> 8) & 0xFF;
  hash[19] = h4 & 0xFF;
  
  return std::string(reinterpret_cast<char*>(hash), 20);
}

// Base64编码实现（简化版）
std::string base64Encode(const std::string& input) {
  const std::string base64Chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string output;
  int i = 0;
  int j = 0;
  unsigned char charArray3[3];
  unsigned char charArray4[4];
  
  const unsigned char* bytesToEncode = reinterpret_cast<const unsigned char*>(input.c_str());
  int inLen = input.size();
  
  while (inLen--) {
    charArray3[i++] = *(bytesToEncode++);
    if (i == 3) {
      charArray4[0] = (charArray3[0] & 0xfc) >> 2;
      charArray4[1] = ((charArray3[0] & 0x03) << 4) + ((charArray3[1] & 0xf0) >> 4);
      charArray4[2] = ((charArray3[1] & 0x0f) << 2) + ((charArray3[2] & 0xc0) >> 6);
      charArray4[3] = charArray3[2] & 0x3f;
      
      for(i = 0; (i <4) ; i++)
        output += base64Chars[charArray4[i]];
      i = 0;
    }
  }
  
  if (i)
  {
    for(j = i; j < 3; j++)
      charArray3[j] = '\0';
    
    charArray4[0] = (charArray3[0] & 0xfc) >> 2;
    charArray4[1] = ((charArray3[0] & 0x03) << 4) + ((charArray3[1] & 0xf0) >> 4);
    charArray4[2] = ((charArray3[1] & 0x0f) << 2) + ((charArray3[2] & 0xc0) >> 6);
    charArray4[3] = charArray3[2] & 0x3f;
    
    for (j = 0; (j < i + 1); j++)
      output += base64Chars[charArray4[j]];
    
    while((i++ < 3))
      output += '=';
  }
  
  return output;
}

std::string getStatusCodeMessage(int statusCode) {
  switch (statusCode) {
    case 200: return "OK";
    case 400: return "Bad Request";
    case 404: return "Not Found";
    case 101: return "Switching Protocols";
    default: return "Unknown Status";
  }
}

std::string getStatusCodeMessage(int statusCode) {
  switch (statusCode) {
    case 200: return "OK";
    case 400: return "Bad Request";
    case 404: return "Not Found";
    case 101: return "Switching Protocols";
    default: return "Unknown Status";
  }
}

void MonitorServer::sendHttpResponse(const TcpConnectionPtr& conn, int statusCode, const std::string& contentType, const std::string& content) {
  std::ostringstream response;
  response << "HTTP/1.1 " << statusCode << " " << getStatusCodeMessage(statusCode) << "\r\n";
  response << "Content-Type: " << contentType << "\r\n";
  response << "Content-Length: " << content.size() << "\r\n";
  response << "Connection: close\r\n";
  response << "\r\n";
  response << content;
  
  conn->send(response.str());
}

void MonitorServer::handleWebSocketHandshake(const TcpConnectionPtr& conn, const std::string& request) {
  // 提取Sec-WebSocket-Key
  size_t keyPos = request.find("Sec-WebSocket-Key: ");
  if (keyPos == std::string::npos) {
    sendHttpResponse(conn, 400, "text/plain", "Bad WebSocket Handshake");
    return;
  }
  
  keyPos += 19; // 跳过"Sec-WebSocket-Key: "
  size_t keyEnd = request.find("\r\n", keyPos);
  std::string key = request.substr(keyPos, keyEnd - keyPos);
  
  // 去除空格
  key.erase(std::remove_if(key.begin(), key.end(), ::isspace), key.end());
  
  // 构建握手响应
  std::string acceptKey = key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
  std::string sha1Hash = sha1(acceptKey);
  std::string base64Hash = base64Encode(sha1Hash);
  
  std::ostringstream response;
  response << "HTTP/1.1 101 Switching Protocols\r\n";
  response << "Upgrade: websocket\r\n";
  response << "Connection: Upgrade\r\n";
  response << "Sec-WebSocket-Accept: " << base64Hash << "\r\n";
  response << "\r\n";
  
  conn->send(response.str());
  
  // 保存WebSocket连接
  MutexLockGuard lock(wsMutex_);
  wsConnections_[conn->name()] = conn;
}



bool MonitorServer::handleWebSocketUpgrade(const TcpConnectionPtr& conn, const std::string& request) {
  // 提取Sec-WebSocket-Key
  size_t keyPos = request.find("Sec-WebSocket-Key: ");
  if (keyPos == std::string::npos) {
    return false;
  }
  
  keyPos += 19; // 跳过"Sec-WebSocket-Key: "
  size_t keyEnd = request.find("\r\n", keyPos);
  std::string key = request.substr(keyPos, keyEnd - keyPos);
  
  // 去除空格
  key.erase(std::remove_if(key.begin(), key.end(), ::isspace), key.end());
  
  // 构建握手响应
  std::string acceptKey = key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
  std::string sha1Hash = sha1(acceptKey);
  std::string base64Hash = base64Encode(sha1Hash);
  
  std::ostringstream response;
  response << "HTTP/1.1 101 Switching Protocols\r\n";
  response << "Upgrade: websocket\r\n";
  response << "Connection: Upgrade\r\n";
  response << "Sec-WebSocket-Accept: " << base64Hash << "\r\n";
  response << "\r\n";
  
  conn->send(response.str());
  
  // 保存WebSocket连接
  MutexLockGuard lock(wsMutex_);
  wsConnections_[conn->name()] = conn;
  
  return true;
}

void MonitorServer::handleWebSocketFrame(const TcpConnectionPtr& conn, const std::string& frame) {
  if (frame.size() < 2) {
    return; // 无效帧
  }
  
  uint8_t firstByte = frame[0];
  uint8_t secondByte = frame[1];
  
  bool fin = (firstByte & 0x80) != 0;
  uint8_t opcode = firstByte & 0x0F;
  bool masked = (secondByte & 0x80) != 0;
  size_t payloadLength = secondByte & 0x7F;
  
  size_t offset = 2;
  
  if (payloadLength == 126) {
    if (frame.size() < 4) return;
    payloadLength = (static_cast<size_t>(frame[2]) << 8) | frame[3];
    offset = 4;
  } else if (payloadLength == 127) {
    if (frame.size() < 10) return;
    // 不支持大帧
    return;
  }
  
  std::string payload;
  
  if (masked) {
    if (frame.size() < offset + 4) return;
    uint8_t mask[4] = {frame[offset], frame[offset+1], frame[offset+2], frame[offset+3]};
    offset += 4;
    
    if (frame.size() < offset + payloadLength) return;
    
    payload.resize(payloadLength);
    for (size_t i = 0; i < payloadLength; ++i) {
      payload[i] = frame[offset + i] ^ mask[i % 4];
    }
  } else {
    if (frame.size() < offset + payloadLength) return;
    payload = frame.substr(offset, payloadLength);
  }
  
  // 处理不同类型的帧
  switch (opcode) {
    case 0x1: // 文本帧
      LOG_INFO << "WebSocket text frame: " << payload;
      break;
    case 0x2: // 二进制帧
      LOG_INFO << "WebSocket binary frame, size: " << payload.size();
      break;
    case 0x8: // 关闭帧
      conn->shutdown();
      break;
    case 0x9: // Ping帧
      sendWebSocketFrame(conn, payload, 0xA); // 回复Pong帧
      break;
    case 0xA: // Pong帧
      break;
    default:
      LOG_WARN << "Unknown WebSocket opcode: " << static_cast<int>(opcode);
  }
}

void MonitorServer::sendWebSocketFrame(const TcpConnectionPtr& conn, const std::string& payload, uint8_t opcode) {
  std::string frame;
  
  // 帧头
  uint8_t firstByte = opcode | 0x80; // FIN = 1
  frame.push_back(firstByte);
  
  // 负载长度
  size_t payloadLength = payload.size();
  if (payloadLength < 126) {
    frame.push_back(payloadLength | 0x80); // Mask = 1（客户端需要掩码，服务器不需要）
  } else if (payloadLength <= 0xFFFF) {
    frame.push_back(126 | 0x80);
    frame.push_back((payloadLength >> 8) & 0xFF);
    frame.push_back(payloadLength & 0xFF);
  } else {
    frame.push_back(127 | 0x80);
    for (int i = 7; i >= 0; --i) {
      frame.push_back((payloadLength >> (i * 8)) & 0xFF);
    }
  }
  
  // 掩码（服务器发送不需要掩码）
  // 这里简化处理，不使用掩码
  
  // 负载数据
  frame.append(payload);
  
  conn->send(frame);
}

std::string MonitorServer::generateStatsJson() {
  MutexLockGuard lock(mutex_);
  const auto& stats = proxy_->getStats();
  
  std::ostringstream oss;
  oss << "{";
  oss << "\"activeConnections\":" << currentStats_.activeConnections << ",";
  oss << "\"totalConnections\":" << currentStats_.totalConnections << ",";
  oss << "\"bytesSentPerSecond\":" << currentStats_.bytesSentPerSecond << ",";
  oss << "\"bytesReceivedPerSecond\":" << currentStats_.bytesReceivedPerSecond << ",";
  oss << "\"messagesPerSecond\":" << currentStats_.messagesPerSecond << ",";
  oss << "\"retransmitRate\":" << currentStats_.retransmitRate << ",";
  oss << "\"dropRate\":" << currentStats_.dropRate << ",";
  oss << "\"avgLatencyMs\":" << currentStats_.avgLatencyMs << ",";
  oss << "\"maxLatencyMs\":" << currentStats_.maxLatencyMs << ",";
  oss << "\"totalBytesSent\":" << stats.totalBytesSent.get() << ",";
  oss << "\"totalBytesReceived\":" << stats.totalBytesReceived.get() << ",";
  oss << "\"totalMessages\":" << stats.totalMessages.get() << ",";
  oss << "\"totalRetransmissions\":" << stats.totalRetransmissions.get() << ",";
  oss << "\"totalDroppedPackets\":" << stats.totalDroppedPackets.get();
  oss << "}";
  
  return oss.str();
}
