#include <muduo/base/Logging.h>
#include <muduo/base/LogFile.h>
#include <muduo/base/AsyncLogging.h>
#include "IoTGateway.h"

void initLogging() {
    // 初始化异步日志
    muduo::base::AsyncLogging* asyncLog = new muduo::base::AsyncLogging("IoTGateway", 1024*1024*10);
    muduo::base::Logger::setOutput(std::bind(&muduo::base::AsyncLogging::append, asyncLog, std::placeholders::_1, std::placeholders::_2));
    asyncLog->start();

    // 设置日志级别
    muduo::base::Logger::setLogLevel(muduo::base::Logger::INFO);
}

int main(int argc, char* argv[]) {
    // 初始化日志
    initLogging();

    LOG_INFO << "IoT Gateway starting...";

    // 解析命令行参数
    std::string configFile;
    int tcpPort = 8888;
    int udpPort = 8889;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "-c") == 0 || strcmp(argv[i], "--config") == 0) {
            if (i + 1 < argc) {
                configFile = argv[i + 1];
                i++;
            } else {
                LOG_FATAL << "Config file path not specified";
                return 1;
            }
        } else if (strcmp(argv[i], "-p") == 0 || strcmp(argv[i], "--port") == 0) {
            if (i + 1 < argc) {
                tcpPort = atoi(argv[i + 1]);
                udpPort = tcpPort;
                i++;
            } else {
                LOG_FATAL << "Port number not specified";
                return 1;
            }
        } else if (strcmp(argv[i], "-t") == 0 || strcmp(argv[i], "--tcp-port") == 0) {
            if (i + 1 < argc) {
                tcpPort = atoi(argv[i + 1]);
                i++;
            } else {
                LOG_FATAL << "TCP port number not specified";
                return 1;
            }
        } else if (strcmp(argv[i], "-u") == 0 || strcmp(argv[i], "--udp-port") == 0) {
            if (i + 1 < argc) {
                udpPort = atoi(argv[i + 1]);
                i++;
            } else {
                LOG_FATAL << "UDP port number not specified";
                return 1;
            }
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            std::cout << "Usage: IoTGateway [options]\n";
            std::cout << "Options:\n";
            std::cout << "  -c, --config <file>  Load config from file\n";
            std::cout << "  -p, --port <port>    Set both TCP and UDP port\n";
            std::cout << "  -t, --tcp-port <port> Set TCP port\n";
            std::cout << "  -u, --udp-port <port> Set UDP port\n";
            std::cout << "  -h, --help            Show this help message\n";
            return 0;
        } else {
            LOG_FATAL << "Unknown option: " << argv[i];
            return 1;
        }
    }

    try {
        // 创建并启动网关
        IoTGateway gateway;
        if (!configFile.empty()) {
            if (!gateway.init(configFile)) {
                LOG_FATAL << "Failed to initialize IoT Gateway from config file: " << configFile;
                return 1;
            }
        } else {
            // 使用命令行参数指定的端口
            IoTGateway gateway(tcpPort, udpPort);
            gateway.start();
            return 0;
        }
        
        gateway.start();
    } catch (const std::exception& e) {
        LOG_FATAL << "IoT Gateway failed to start: " << e.what();
        return 1;
    }

    return 0;
}
