#include "iot-proxy/MonitorServer.h"
#include "muduo/base/Logging.h"
#include "muduo/base/FileUtil.h"
#include <sstream>
#include <fstream>
#include <vector>
#include <algorithm>
#include <iterator>

using namespace muduo;
using namespace muduo::net;

namespace iot {

namespace {

const std::string kContentTypeJson = "application/json; charset=utf-8";
const std::string kContentTypeHtml = "text/html; charset=utf-8";
const std::string kContentTypeCss = "text/css; charset=utf-8";
const std::string kContentTypeJs = "application/javascript; charset=utf-8";
const std::string kContentTypePng = "image/png";
const std::string kContentTypeJpeg = "image/jpeg";

// 分割字符串
std::vector<std::string> splitString(const std::string& str, char delimiter) {
  std::vector<std::string> tokens;
  std::string token;
  std::istringstream tokenStream(str);
  while (std::getline(tokenStream, token, delimiter)) {
    tokens.push_back(token);
  }
  return tokens;
}

// 修剪字符串
std::string trimString(const std::string& str) {
  size_t first = str.find_first_not_of(' ');
  if (first == std::string::npos) {
    return "";
  }
  size_t last = str.find_last_not_of(' ');
  return str.substr(first, (last - first + 1));
}

} // namespace

MonitorServer::MonitorServer(EventLoop* loop,
                             const InetAddress& listenAddr,
                             IoTMessageProxy* messageProxy)
  : server_(loop, listenAddr, "MonitorServer"),
    loop_(loop),
    messageProxy_(messageProxy) {
  
  server_.setConnectionCallback(
      std::bind(&MonitorServer::onConnection, this, _1));
  server_.setMessageCallback(
      std::bind(&MonitorServer::onMessage, this, _1, _2, _3));
  
  // 默认静态文件目录
  staticFileDir_ = "./web/public";
}

MonitorServer::~MonitorServer() {
  stop();
}

void MonitorServer::start() {
  LOG_INFO << "Starting Monitor Server on " << server_.ipPort();
  server_.start();
}

void MonitorServer::stop() {
  server_.stop();
}

void MonitorServer::onConnection(const TcpConnectionPtr& conn) {
  LOG_INFO << "Monitor Server connection " << conn->name()
           << (conn->connected() ? " UP" : " DOWN");
}

void MonitorServer::onMessage(const TcpConnectionPtr& conn,
                              Buffer* buf,
                              Timestamp receiveTime) {
  std::string request = buf->retrieveAllAsString();
  handleHttpRequest(conn, request);
}

void MonitorServer::handleHttpRequest(const TcpConnectionPtr& conn,
                                      const std::string& request) {
  try {
    std::istringstream requestStream(request);
    std::string line;
    
    // 解析请求行
    if (!std::getline(requestStream, line)) {
      sendHttpResponse(conn, 400, "Bad Request", kContentTypeJson,
                      createErrorResponse(400, "Invalid request"));
      return;
    }
    
    std::vector<std::string> requestLine = splitString(line, ' ');
    if (requestLine.size() < 3) {
      sendHttpResponse(conn, 400, "Bad Request", kContentTypeJson,
                      createErrorResponse(400, "Invalid request line"));
      return;
    }
    
    std::string method = requestLine[0];
    std::string path = requestLine[1];
    
    // 忽略HTTP版本和头部
    while (std::getline(requestStream, line) && line != "\r") {
      // 跳过头部
    }
    
    routeRequest(conn, path, method);
  } catch (const std::exception& e) {
    LOG_ERROR << "Exception handling HTTP request: " << e.what();
    sendHttpResponse(conn, 500, "Internal Server Error", kContentTypeJson,
                    createErrorResponse(500, "Internal server error"));
  }
}

void MonitorServer::routeRequest(const TcpConnectionPtr& conn,
                                 const std::string& path,
                                 const std::string& method) {
  LOG_DEBUG << "HTTP Request: " << method << " " << path;
  
  if (method != "GET") {
    sendHttpResponse(conn, 405, "Method Not Allowed", kContentTypeJson,
                    createErrorResponse(405, "Method not allowed"));
    return;
  }
  
  if (path == "/" || path == "/index.html") {
    sendStaticFile(conn, "/index.html");
  } else if (path == "/api/status") {
    handleApiStatus(conn);
  } else if (path == "/api/terminals") {
    handleApiTerminals(conn);
  } else if (path == "/api/statistics") {
    handleApiStatistics(conn);
  } else if (path == "/api/message-queue") {
    handleApiMessageQueue(conn);
  } else {
    // 尝试静态文件
    sendStaticFile(conn, path);
  }
}

void MonitorServer::handleApiStatus(const TcpConnectionPtr& conn) {
  IoTMessageProxy::Statistics stats = messageProxy_->getStatistics();
  
  std::ostringstream oss;
  oss << "{";
  oss << "\"status\": \"ok\",";
  oss << "\"timestamp\": " << Timestamp::now().microSecondsSinceEpoch() << ",";
  oss << "\"totalConnections\": " << stats.totalConnections << ",";
  oss << "\"currentConnections\": " << stats.currentConnections << ",";
  oss << "\"totalMessages\": " << stats.totalMessages << ",";
  oss << "\"bytesSent\": " << stats.bytesSent << ",";
  oss << "\"bytesReceived\": " << stats.bytesReceived;
  oss << "}";
  
  sendHttpResponse(conn, 200, "OK", kContentTypeJson, oss.str());
}

void MonitorServer::handleApiTerminals(const TcpConnectionPtr& conn) {
  std::vector<TerminalInfo> terminals = messageProxy_->getAllTerminals();
  
  std::ostringstream oss;
  oss << "{";
  oss << "\"status\": \"ok\",";
  oss << "\"total\": " << terminals.size() << ",";
  oss << "\"terminals\": [";
  
  for (size_t i = 0; i < terminals.size(); ++i) {
    if (i > 0) {
      oss << ",";
    }
    
    const TerminalInfo& info = terminals[i];
    oss << "{";
    oss << "\"id\": \"" << info.terminalId << "\",";
    oss << "\"type\": " << static_cast<int>(info.type) << ",";
    oss << "\"connected\": " << (info.isConnected ? "true" : "false") << ",";
    oss << "\"latitude\": " << info.location.latitude << ",";
    oss << "\"longitude\": " << info.location.longitude << ",";
    oss << "\"lastActive\": " << info.lastActiveTime.microSecondsSinceEpoch();
    oss << "}";
  }
  
  oss << "]}";
  
  sendHttpResponse(conn, 200, "OK", kContentTypeJson, oss.str());
}

void MonitorServer::handleApiStatistics(const TcpConnectionPtr& conn) {
  IoTMessageProxy::Statistics stats = messageProxy_->getStatistics();
  
  std::ostringstream oss;
  oss << "{";
  oss << "\"status\": \"ok\",";
  oss << "\"totalMessages\": " << stats.totalMessages << ",";
  oss << "\"messagesByPriority\": {";
  oss << "\"low\": " << stats.messagesByPriority[static_cast<int>(MessagePriority::LOW)] << ",";
  oss << "\"medium\": " << stats.messagesByPriority[static_cast<int>(MessagePriority::MEDIUM)] << ",";
  oss << "\"high\": " << stats.messagesByPriority[static_cast<int>(MessagePriority::HIGH)] << ",";
  oss << "\"emergency\": " << stats.messagesByPriority[static_cast<int>(MessagePriority::EMERGENCY)];
  oss << "},";
  oss << "\"compressedMessages\": " << stats.compressedMessages << ",";
  oss << "\"avgCompressionRatio\": " << stats.avgCompressionRatio << ",";
  oss << "\"bytesSent\": " << stats.bytesSent << ",";
  oss << "\"bytesReceived\": " << stats.bytesReceived;
  oss << "}";
  
  sendHttpResponse(conn, 200, "OK", kContentTypeJson, oss.str());
}

void MonitorServer::handleApiMessageQueue(const TcpConnectionPtr& conn) {
  // 注意：messageQueue_的size()方法不是线程安全的，需要在IoTMessageProxy中添加线程安全的统计方法
  // 这里暂时返回模拟数据
  std::ostringstream oss;
  oss << "{";
  oss << "\"status\": \"ok\",";
  oss << "\"totalMessages\": 0,";
  oss << "\"messagesByPriority\": {";
  oss << "\"low\": 0,";
  oss << "\"medium\": 0,";
  oss << "\"high\": 0,";
  oss << "\"emergency\": 0";
  oss << "}}";
  
  sendHttpResponse(conn, 200, "OK", kContentTypeJson, oss.str());
}

void MonitorServer::sendHttpResponse(const TcpConnectionPtr& conn,
                                     int statusCode,
                                     const std::string& statusMessage,
                                     const std::string& contentType,
                                     const std::string& content) {
  std::ostringstream response;
  
  // 状态行
  response << "HTTP/1.1 " << statusCode << " " << statusMessage << "\r\n";
  
  // 响应头部
  response << "Server: IoT-Monitor/1.0\r\n";
  response << "Content-Type: " << contentType << "\r\n";
  response << "Content-Length: " << content.size() << "\r\n";
  response << "Connection: close\r\n";
  response << "Access-Control-Allow-Origin: *\r\n";
  response << "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n";
  response << "Access-Control-Allow-Headers: Content-Type\r\n";
  response << "\r\n";
  
  // 响应体
  response << content;
  
  conn->send(response.str());
}

void MonitorServer::sendStaticFile(const TcpConnectionPtr& conn,
                                   const std::string& filePath) {
  std::string fullPath = staticFileDir_ + filePath;
  
  std::string content;
  if (readFile(fullPath, content)) {
    std::string contentType = getMimeType(fullPath);
    sendHttpResponse(conn, 200, "OK", contentType, content);
  } else {
    LOG_WARN << "File not found: " << fullPath;
    sendHttpResponse(conn, 404, "Not Found", kContentTypeJson,
                    createErrorResponse(404, "File not found"));
  }
}

std::string MonitorServer::getMimeType(const std::string& filePath) const {
  size_t dotPos = filePath.find_last_of('.');
  if (dotPos == std::string::npos) {
    return "application/octet-stream";
  }
  
  std::string extension = filePath.substr(dotPos + 1);
  
  if (extension == "html" || extension == "htm") {
    return kContentTypeHtml;
  } else if (extension == "css") {
    return kContentTypeCss;
  } else if (extension == "js" || extension == "json") {
    return kContentTypeJs;
  } else if (extension == "png") {
    return kContentTypePng;
  } else if (extension == "jpg" || extension == "jpeg") {
    return kContentTypeJpeg;
  } else {
    return "application/octet-stream";
  }
}

bool MonitorServer::readFile(const std::string& filePath,
                             std::string& content) const {
  try {
    std::ifstream file(filePath, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
      return false;
    }
    
    std::streamsize size = file.tellg();
    file.seekg(0, std::ios::beg);
    
    content.resize(size);
    if (!file.read(&content[0], size)) {
      return false;
    }
    
    return true;
  } catch (...) {
    return false;
  }
}

std::string MonitorServer::createJsonResponse(const std::string& data) const {
  return "{\"status\":\"ok\",\"data\":" + data + "}";
}

std::string MonitorServer::createErrorResponse(int errorCode,
                                               const std::string& message) const {
  std::ostringstream oss;
  oss << "{\"status\":\"error\",\"code\":" << errorCode
      << ",\"message\":\"" << message << "\"}";
  return oss.str();
}

} // namespace iot
