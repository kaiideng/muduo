#include "iot-proxy/IoTMessageProxy.h"
#include "iot-proxy/MonitorServer.h"
#include "muduo/base/Logging.h"
#include "muduo/net/EventLoop.h"
#include <iostream>
#include <string>
#include <thread>

using namespace muduo;
using namespace muduo::net;
using namespace iot;

// 打印帮助信息
void printHelp() {
    std::cout << "车联网消息代理系统\n";
    std::cout << "Usage: iot-messaging-proxy [options]\n";
    std::cout << "Options:\n";
    std::cout << "  -h, --help          显示帮助信息\n";
    std::cout << "  -p, --port <port>   设置消息代理端口 (默认: 9000)\n";
    std::cout << "  -m, --monitor-port <port> 设置监控服务器端口 (默认: 8080)\n";
    std::cout << "  -t, --threads <num> 设置IO线程数 (默认: 8)\n";
    std::cout << "  -v, --version       显示版本信息\n";
    std::cout << "Example:\n";
    std::cout << "  iot-messaging-proxy -p 9000 -m 8080 -t 8\n";
}

// 打印版本信息
void printVersion() {
    std::cout << "车联网消息代理系统 v1.0.0\n";
    std::cout << "基于 Muduo C++ 网络库开发\n";
    std::cout << "支持高并发、优先级消息调度、地理位置路由等功能\n";
}

// 解析命令行参数
bool parseCommandLine(int argc, char* argv[],
                      uint16_t& proxyPort,
                      uint16_t& monitorPort,
                      int& ioThreads) {
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        
        if (arg == "-h" || arg == "--help") {
            printHelp();
            return false;
        } else if (arg == "-v" || arg == "--version") {
            printVersion();
            return false;
        } else if (arg == "-p" || arg == "--port") {
            if (i + 1 < argc) {
                proxyPort = static_cast<uint16_t>(std::stoi(argv[++i]));
            } else {
                std::cerr << "错误: -p/--port 参数需要端口号\n";
                return false;
            }
        } else if (arg == "-m" || arg == "--monitor-port") {
            if (i + 1 < argc) {
                monitorPort = static_cast<uint16_t>(std::stoi(argv[++i]));
            } else {
                std::cerr << "错误: -m/--monitor-port 参数需要端口号\n";
                return false;
            }
        } else if (arg == "-t" || arg == "--threads") {
            if (i + 1 < argc) {
                ioThreads = std::stoi(argv[++i]);
                if (ioThreads < 1) {
                    std::cerr << "错误: 线程数必须大于0\n";
                    return false;
                }
            } else {
                std::cerr << "错误: -t/--threads 参数需要线程数\n";
                return false;
            }
        } else {
            std::cerr << "错误: 未知参数: " << arg << "\n";
            std::cerr << "使用 -h 或 --help 查看帮助信息\n";
            return false;
        }
    }
    return true;
}

int main(int argc, char* argv[]) {
    // 默认配置
    uint16_t proxyPort = 9000;
    uint16_t monitorPort = 8080;
    int ioThreads = 8;

    // 解析命令行参数
    if (!parseCommandLine(argc, argv, proxyPort, monitorPort, ioThreads)) {
        return 1;
    }

    // 初始化日志
    Logger::setLogLevel(Logger::INFO);
    LOG_INFO << "车联网消息代理系统启动中...";
    LOG_INFO << "版本: 1.0.0";
    LOG_INFO << "IO线程数: " << ioThreads;
    LOG_INFO << "消息代理端口: " << proxyPort;
    LOG_INFO << "监控服务器端口: " << monitorPort;

    try {
        // 创建主事件循环
        EventLoop loop;

        // 创建消息代理实例
        InetAddress proxyAddr(proxyPort);
        IoTMessageProxy messageProxy(&loop, proxyAddr, ioThreads);

        // 创建监控服务器实例
        InetAddress monitorAddr(monitorPort);
        MonitorServer monitorServer(&loop, monitorAddr, &messageProxy);

        // 启动监控服务器
        monitorServer.start();
        LOG_INFO << "监控服务器已启动，访问地址: http://localhost:" << monitorPort;

        // 启动消息代理
        messageProxy.start();
        LOG_INFO << "消息代理服务已启动，端口: " << proxyPort;
        LOG_INFO << "系统已就绪，可以开始处理连接...";

        // 运行事件循环
        loop.loop();

    } catch (const std::exception& e) {
        LOG_FATAL << "系统启动失败: " << e.what();
        std::cerr << "系统启动失败: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}
