// Copyright (c) 2024 Vehicle Message Broker Project
// Use of this source code is governed by a BSD-style license

#include "WebApiServer.h"
#include "muduo/base/Logging.h"
#include "muduo/base/TimeZone.h"
#include "muduo/base/Date.h"
#include "muduo/net/Endian.h"
#include "muduo/net/HttpContext.h"
#include "muduo/net/HttpClient.h"
#include <sstream>
#include <iostream>
#include <algorithm>

using namespace muduo;
using namespace muduo::net;

WebApiServer::WebApiServer(EventLoop* loop, const InetAddress& listenAddr, VehicleMessageBroker* broker)
  : server_(loop, listenAddr, "WebApiServer"),
    broker_(broker)
{
  server_.setHttpCallback(
      std::bind(&WebApiServer::onHttpRequest, this, _1, _2));
  
  LOG_INFO << "WebApiServer::WebApiServer";
}

WebApiServer::~WebApiServer()
{
  LOG_INFO << "WebApiServer::~WebApiServer";
}

void WebApiServer::start()
{
  server_.start();
  LOG_INFO << "Web API server started on port " << server_.server().port();
}

void WebApiServer::onHttpRequest(const HttpRequest& req, HttpResponse* resp)
{
  LOG_DEBUG << "Received HTTP request: " << req.methodString() << " " << req.path();
  
  // 设置CORS头部，允许跨域请求
  resp->addHeader("Access-Control-Allow-Origin", "*");
  resp->addHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
  resp->addHeader("Access-Control-Allow-Headers", "Content-Type");
  
  // 处理OPTIONS请求
  if (req.method() == HttpRequest::kOptions)
  {
    resp->setStatusCode(HttpResponse::k200Ok);
    resp->setStatusMessage("OK");
    resp->setContentType("text/plain");
    return;
  }
  
  // 处理GET请求
  if (req.method() == HttpRequest::kGet)
  {
    if (req.path() == "/api/system/status")
    {
      handleSystemStatus(req, resp);
    }
    else if (req.path() == "/api/terminals/list")
    {
      handleTerminalList(req, resp);
    }
    else if (req.path() == "/api/messages/stats")
    {
      handleMessageStats(req, resp);
    }
    else if (req.path() == "/api/compression/stats")
    {
      handleCompressionStats(req, resp);
    }
    else if (req.path() == "/api/routing/stats")
    {
      handleRoutingStats(req, resp);
    }
    else if (req.path() == "/" || req.path() == "/index.html")
    {
      // 提供静态文件服务，返回Web前端页面
      // 注意：在实际生产环境中，应该使用专门的静态文件服务器
      // 这里为了简化演示，直接返回一个简单的HTML页面
      std::string htmlContent = R"(
<!DOCTYPE html>
<html lang="zh-CN">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>车联网消息代理监控系统</title>
    <style>
        body {
            font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, sans-serif;
            background: linear-gradient(135deg, #667eea 0%, #764ba2 100%);
            color: #333;
            line-height: 1.6;
            min-height: 100vh;
            padding: 20px;
        }
        .container {
            max-width: 1200px;
            margin: 0 auto;
        }
        header {
            background: rgba(255, 255, 255, 0.95);
            border-radius: 12px;
            padding: 24px 32px;
            margin-bottom: 32px;
            box-shadow: 0 10px 30px rgba(0, 0, 0, 0.1);
        }
        h1 {
            font-size: 28px;
            font-weight: 700;
            color: #2d3748;
            margin: 0;
            display: flex;
            align-items: center;
            gap: 12px;
        }
        .dashboard {
            display: grid;
            grid-template-columns: repeat(auto-fit, minmax(280px, 1fr));
            gap: 24px;
            margin-bottom: 32px;
        }
        .card {
            background: rgba(255, 255, 255, 0.95);
            border-radius: 12px;
            padding: 24px;
            box-shadow: 0 10px 30px rgba(0, 0, 0, 0.1);
            transition: transform 0.3s ease, box-shadow 0.3s ease;
        }
        .card:hover {
            transform: translateY(-5px);
            box-shadow: 0 15px 40px rgba(0, 0, 0, 0.15);
        }
        .card-value {
            font-size: 36px;
            font-weight: 700;
            color: #2d3748;
            margin-bottom: 8px;
        }
        .card-description {
            font-size: 14px;
            color: #718096;
        }
    </style>
</head>
<body>
    <div class="container">
        <header>
            <h1>
                <i class="fas fa-project-diagram"></i>
                车联网消息代理监控系统
            </h1>
        </header>
        
        <div class="dashboard">
            <div class="card">
                <div class="card-value" id="onlineTerminals">0</div>
                <div class="card-description">在线终端数量</div>
            </div>
            
            <div class="card">
                <div class="card-value" id="messageRate">0</div>
                <div class="card-description">消息调度率 (条/秒)</div>
            </div>
            
            <div class="card">
                <div class="card-value" id="compressionRatio">0%</div>
                <div class="card-description">压缩效率</div>
            </div>
            
            <div class="card">
                <div class="card-value" id="pendingMessages">0</div>
                <div class="card-description">待发送消息</div>
            </div>
        </div>
    </div>
    
    <script>
        // 从API获取数据并更新页面
        async function fetchData() {
            try {
                // 获取系统状态
                const statusResponse = await fetch('/api/system/status');
                const statusData = await statusResponse.json();
                
                if (statusData.success) {
                    document.getElementById('onlineTerminals').textContent = statusData.data.online_terminals.toLocaleString();
                    document.getElementById('pendingMessages').textContent = statusData.data.pending_messages.toLocaleString();
                }
                
                // 获取消息统计
                const messageResponse = await fetch('/api/messages/stats');
                const messageData = await messageResponse.json();
                
                if (messageData.success) {
                    document.getElementById('messageRate').textContent = messageData.data.message_rate.toLocaleString();
                }
                
                // 获取压缩统计
                const compressionResponse = await fetch('/api/compression/stats');
                const compressionData = await compressionResponse.json();
                
                if (compressionData.success) {
                    document.getElementById('compressionRatio').textContent = Math.round(compressionData.data.compression_ratio * 100) + '%';
                }
            } catch (error) {
                console.error('Failed to fetch data:', error);
            }
        }
        
        // 初始数据加载
        fetchData();
        
        // 每5秒更新一次数据
        setInterval(fetchData, 5000);
    </script>
</body>
</html>
      )"; 
      
      resp->setStatusCode(HttpResponse::k200Ok);
      resp->setStatusMessage("OK");
      resp->setContentType("text/html; charset=utf-8");
      resp->setBody(htmlContent);
    }
    else
    {
      // 未找到请求的路径
      generateErrorResponse(resp, HttpResponse::k404NotFound, "Path not found");
    }
  }
  else
  {
    // 不支持的HTTP方法
    generateErrorResponse(resp, HttpResponse::k405MethodNotAllowed, "Method not allowed");
  }
}

void WebApiServer::handleSystemStatus(const HttpRequest& req, HttpResponse* resp)
{
  // 模拟系统状态数据
  int onlineTerminals = 125680;  // 在线终端数量
  int pendingMessages = 342;        // 待发送消息数量
  
  // 构建JSON响应
  std::ostringstream jsonStream;
  jsonStream << "{";
  jsonStream << "\"success\": true,";
  jsonStream << "\"data\": {";
  jsonStream << "\"online_terminals\": " << onlineTerminals << ",";
  jsonStream << "\"pending_messages\": " << pendingMessages << ",";
  jsonStream << "\"system_time\": \"" << Date::now().toFormattedString(false) << "\"";
  jsonStream << "}}";
  
  generateJsonResponse(resp, jsonStream.str());
}

void WebApiServer::handleTerminalList(const HttpRequest& req, HttpResponse* resp)
{
  // 模拟终端列表数据
  int terminalCount = 10;  // 返回10个终端信息
  
  // 构建JSON响应
  std::ostringstream jsonStream;
  jsonStream << "{";
  jsonStream << "\"success\": true,";
  jsonStream << "\"data\": {";
  jsonStream << "\"terminals\": [";
  
  for (int i = 0; i < terminalCount; i++) {
    if (i > 0) {
      jsonStream << ",";
    }
    
    std::string terminalId = "TERM" + std::string(6 - std::to_string(i + 1).size(), '0') + std::to_string(i + 1);
    double latitude = 39.0 + (rand() % 100) / 100.0;  // 39.0-39.99
    double longitude = 116.0 + (rand() % 100) / 100.0;  // 116.0-116.99
    
    jsonStream << "{";
    jsonStream << "\"terminal_id\": \"" << terminalId << "\",";
    jsonStream << "\"status\": \"online\",";
    jsonStream << "\"latitude\": " << latitude << ",";
    jsonStream << "\"longitude\": " << longitude << ",";
    jsonStream << "\"last_update\": \"" << Date::now().toFormattedString(false) << "\"";
    jsonStream << "}";
  }
  
  jsonStream << "]";
  jsonStream << "}}";
  
  generateJsonResponse(resp, jsonStream.str());
}

void WebApiServer::handleMessageStats(const HttpRequest& req, HttpResponse* resp)
{
  // 模拟消息统计数据
  int messageRate = 3568;  // 消息调度率（条/秒）
  int urgentMessages = 124; // 紧急消息数量
  int highMessages = 456;   // 高优先级消息数量
  int mediumMessages = 1234;// 中优先级消息数量
  int lowMessages = 1754;   // 低优先级消息数量
  
  // 构建JSON响应
  std::ostringstream jsonStream;
  jsonStream << "{";
  jsonStream << "\"success\": true,";
  jsonStream << "\"data\": {";
  jsonStream << "\"message_rate\": " << messageRate << ",";
  jsonStream << "\"urgent_messages\": " << urgentMessages << ",";
  jsonStream << "\"high_messages\": " << highMessages << ",";
  jsonStream << "\"medium_messages\": " << mediumMessages << ",";
  jsonStream << "\"low_messages\": " << lowMessages << "";
  jsonStream << "}}";
  
  generateJsonResponse(resp, jsonStream.str());
}

void WebApiServer::handleCompressionStats(const HttpRequest& req, HttpResponse* resp)
{
  // 模拟压缩统计数据
  double compressionRatio = 0.68;  // 压缩比（0.68表示压缩后大小为原始的68%）
  int totalCompressed = 156800;    // 总共压缩的消息数量
  int compressionSavings = 72340;   // 压缩节省的字节数
  
  // 构建JSON响应
  std::ostringstream jsonStream;
  jsonStream << "{";
  jsonStream << "\"success\": true,";
  jsonStream << "\"data\": {";
  jsonStream << "\"compression_ratio\": " << compressionRatio << ",";
  jsonStream << "\"total_compressed\": " << totalCompressed << ",";
  jsonStream << "\"compression_savings\": " << compressionSavings << "";
  jsonStream << "}}";
  
  generateJsonResponse(resp, jsonStream.str());
}

void WebApiServer::handleRoutingStats(const HttpRequest& req, HttpResponse* resp)
{
  // 模拟路由统计数据
  int edgeNodes = 8;                // 边缘节点数量
  int routedMessages = 256800;      // 路由的消息数量
  double averageRoutingTime = 15.2; // 平均路由时间（毫秒）
  
  // 构建JSON响应
  std::ostringstream jsonStream;
  jsonStream << "{";
  jsonStream << "\"success\": true,";
  jsonStream << "\"data\": {";
  jsonStream << "\"edge_nodes\": " << edgeNodes << ",";
  jsonStream << "\"routed_messages\": " << routedMessages << ",";
  jsonStream << "\"average_routing_time\": " << averageRoutingTime << "";
  jsonStream << "}}";
  
  generateJsonResponse(resp, jsonStream.str());
}

void WebApiServer::generateJsonResponse(HttpResponse* resp, const std::string& jsonContent)
{
  resp->setStatusCode(HttpResponse::k200Ok);
  resp->setStatusMessage("OK");
  resp->setContentType("application/json; charset=utf-8");
  resp->setBody(jsonContent);
}

void WebApiServer::generateErrorResponse(HttpResponse* resp, int statusCode, const std::string& errorMessage)
{
  // 构建错误响应的JSON内容
  std::ostringstream jsonStream;
  jsonStream << "{";
  jsonStream << "\"success\": false,";
  jsonStream << "\"error\": {";
  jsonStream << "\"code\": " << statusCode << ",";
  jsonStream << "\"message\": \"" << errorMessage << "\"";
  jsonStream << "}}";
  
  resp->setStatusCode(static_cast<HttpResponse::HttpStatusCode>(statusCode));
  resp->setStatusMessage(errorMessage);
  resp->setContentType("application/json; charset=utf-8");
  resp->setBody(jsonStream.str());
}
