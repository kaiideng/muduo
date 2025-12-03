// Copyright (c) 2024 Vehicle Message Broker Project
// Use of this source code is governed by a BSD-style license

#ifndef WEB_API_SERVER_H
#define WEB_API_SERVER_H

#include "muduo/net/TcpServer.h"
#include "muduo/net/HttpServer.h"
#include "muduo/net/HttpRequest.h"
#include "muduo/net/HttpResponse.h"
#include "VehicleMessageBroker.h"
#include <string>
#include <functional>

namespace muduo
{
namespace net
{

class WebApiServer : noncopyable
{
public:
  WebApiServer(EventLoop* loop, const InetAddress& listenAddr, VehicleMessageBroker* broker);
  ~WebApiServer();
  
  // 启动Web API服务器
  void start();
  
private:
  // HTTP请求处理函数
  void onHttpRequest(const HttpRequest& req, HttpResponse* resp);
  
  // 处理获取系统状态的请求
  void handleSystemStatus(const HttpRequest& req, HttpResponse* resp);
  
  // 处理获取终端列表的请求
  void handleTerminalList(const HttpRequest& req, HttpResponse* resp);
  
  // 处理获取消息统计的请求
  void handleMessageStats(const HttpRequest& req, HttpResponse* resp);
  
  // 处理获取压缩效率的请求
  void handleCompressionStats(const HttpRequest& req, HttpResponse* resp);
  
  // 处理获取路由统计的请求
  void handleRoutingStats(const HttpRequest& req, HttpResponse* resp);
  
  // 生成JSON响应
  void generateJsonResponse(HttpResponse* resp, const std::string& jsonContent);
  
  // 生成错误响应
  void generateErrorResponse(HttpResponse* resp, int statusCode, const std::string& errorMessage);
  
private:
  HttpServer server_;  // HTTP服务器
  VehicleMessageBroker* broker_;  // 车辆消息代理服务器指针
};

}  // namespace net
}  // namespace muduo

#endif  // WEB_API_SERVER_H
