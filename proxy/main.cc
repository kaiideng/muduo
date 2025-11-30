#include "MessageProxy.h"
#include <muduo/net/EventLoop.h>
#include <muduo/base/Logging.h>
#include <muduo/base/TimeZone.h>
#include <iostream>
#include <string>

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
    InetAddress listenAddr(ip, port);
    MessageProxy proxy(&loop, listenAddr);

    proxy.start();
    loop.loop();

    return 0;
}
