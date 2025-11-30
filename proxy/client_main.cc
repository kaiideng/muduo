#include "ClientExample.h"
#include <muduo/net/EventLoop.h>
#include <muduo/base/Logging.h>
#include <muduo/base/TimeZone.h>
#include <iostream>
#include <string>
#include <thread>
#include <chrono>

using namespace muduo;
using namespace muduo::net;

int main(int argc, char* argv[])
{
    // 初始化日志系统
    Logger::setLogLevel(Logger::INFO);
    // 设置时区为本地时区
    TimeZone tz(TimeZone::local());
    Logger::setTimeZone(tz);

    if (argc != 3) {
        std::cerr << "Usage: " << argv[0] << " <ip> <port>" << std::endl;
        return 1;
    }

    std::string ip = argv[1];
    uint16_t port = static_cast<uint16_t>(std::stoi(argv[2]));

    EventLoop loop;
    InetAddress serverAddr(ip, port);
    ClientExample client(&loop, serverAddr);

    // 设置消息回调函数
    client.setMessageCallback([](const std::string& message) {
        std::cout << "Received: " << message << std::endl;
    });

    // 连接到代理服务器
    client.connect();

    // 启动事件循环线程
    std::thread loopThread([&loop]() {
        loop.loop();
    });

    // 等待连接建立
    std::this_thread::sleep_for(std::chrono::seconds(1));

    // 示例1: 订阅主题
    client.sendCommand("SUBSCRIBE topic1");
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // 示例2: 发布消息
    client.sendCommand("PUBLISH msg1 topic1 Hello, this is a test message.");
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // 示例3: 取消订阅主题
    client.sendCommand("UNSUBSCRIBE topic1");
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // 示例4: 再次发布消息（此时客户端已取消订阅，不会收到消息）
    client.sendCommand("PUBLISH msg2 topic1 This message should not be received.");
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // 断开连接
    client.disconnect();
    std::this_thread::sleep_for(std::chrono::seconds(1));

    // 停止事件循环
    loop.quit();
    loopThread.join();

    return 0;
}
