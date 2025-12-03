#include "VehicleMessageBroker.h"
#include "muduo/base/Logging.h"
#include "muduo/base/TimeZone.h"
#include "muduo/net/EventLoop.h"
#include <iostream>
#include <signal.h>

using namespace muduo;
using namespace muduo::net;

EventLoop* g_loop = nullptr;

void signalHandler(int sig)
{
    LOG_INFO << "Received signal " << sig;
    if (g_loop)
    {
        g_loop->quit();
    }
}

int main(int argc, char* argv[])
{
    // 设置日志
    Logger::setLogLevel(Logger::INFO);
    Logger::setTimeZone(TimeZone(8*3600, "CST"));
    
    // 解析命令行参数
    int port = 9000;
    int numThreads = 4;
    
    if (argc > 1)
    {
        port = atoi(argv[1]);
    }
    
    if (argc > 2)
    {
        numThreads = atoi(argv[2]);
    }
    
    LOG_INFO << "Starting VehicleMessageBroker on port " << port 
             << " with " << numThreads << " threads";
    
    // 安装信号处理程序
    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);
    
    // 创建事件循环
    EventLoop loop;
    g_loop = &loop;
    
    // 创建消息代理服务器
    InetAddress listenAddr(port);
    VehicleMessageBroker broker(&loop, listenAddr, numThreads);
    
    // 设置消息处理回调
    broker.setMessageHandler([](const VehicleMessage& message) {
        LOG_TRACE << "Processing message: " << message.messageId 
                  << " from " << message.sourceId 
                  << " to " << message.targetId 
                  << " priority: " << static_cast<int>(message.priority);
        
        // 可以在这里添加自定义的消息处理逻辑
    });
    
    // 设置终端状态变化回调
    broker.setTerminalStatusChangeHandler([](const std::string& terminalId, bool online) {
        LOG_INFO << "Terminal " << terminalId << " is " << (online ? "online" : "offline");
    });
    
    // 启动服务器
    broker.start();
    
    // 运行事件循环
    loop.loop();
    
    LOG_INFO << "VehicleMessageBroker stopped";
    
    return 0;
}
