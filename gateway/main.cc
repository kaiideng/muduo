// Copyright 2023, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include <muduo/base/Logging.h>
#include <muduo/base/Thread.h>
#include <muduo/net/EventLoop.h>
#include <muduo/net/InetAddress.h>
#include <iostream>
#include <signal.h>
#include <unistd.h>
#include "Gateway.h"
#include "WebMonitorServer.h"

using namespace muduo;
using namespace muduo::net;
using namespace gateway;

EventLoop* g_eventLoop = nullptr;
Gateway* g_gateway = nullptr;
WebMonitorServer* g_webServer = nullptr;

// 信号处理函数
void signalHandler(int sig)
{
    LOG_INFO << "Received signal " << sig << ", shutting down...";
    
    if (g_eventLoop)
    {
        g_eventLoop->quit();
    }
}

// 注册信号处理
void registerSignalHandlers()
{
    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);
    signal(SIGPIPE, SIG_IGN); // 忽略SIGPIPE信号
}

int main(int argc, char* argv[])
{
    // 初始化日志
    Logger::setLogLevel(Logger::INFO);
    LOG_INFO << "Starting distributed message gateway...";

    // 解析命令行参数
    uint16_t gatewayPort = 8888;
    uint16_t webPort = 8080;
    int threadNum = 4;
    
    if (argc > 1)
    {
        gatewayPort = static_cast<uint16_t>(atoi(argv[1]));
    }
    if (argc > 2)
    {
        webPort = static_cast<uint16_t>(atoi(argv[2]));
    }
    if (argc > 3)
    {
        threadNum = atoi(argv[3]);
    }

    LOG_INFO << "Gateway port: " << gatewayPort;
    LOG_INFO << "Web monitor port: " << webPort;
    LOG_INFO << "Thread number: " << threadNum;

    // 注册信号处理
    registerSignalHandlers();

    // 创建事件循环
    EventLoop loop;
    g_eventLoop = &loop;

    // 创建网关
    InetAddress gatewayAddr(gatewayPort);
    Gateway gateway(&loop, gatewayAddr);
    g_gateway = &gateway;

    // 设置线程数
    gateway.setThreadNum(threadNum);

    // 创建Web监控服务器
    InetAddress webAddr(webPort);
    WebMonitorServer webServer(&loop, webAddr, std::bind(&Gateway::getMonitorData, &gateway));
    g_webServer = &webServer;

    // 启动服务
    LOG_INFO << "Starting gateway server...";
    gateway.start();
    
    LOG_INFO << "Starting web monitor server...";
    webServer.start();

    LOG_INFO << "Distributed message gateway started successfully!";
    LOG_INFO << "Gateway listening on: " << gatewayAddr.toIpPort();
    LOG_INFO << "Web monitor listening on: " << webAddr.toIpPort();

    // 运行事件循环
    loop.loop();

    LOG_INFO << "Distributed message gateway stopped.";

    return 0;
}
