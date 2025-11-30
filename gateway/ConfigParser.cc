#include "ConfigParser.h"
#include <fstream>
#include <sstream>
#include <iostream>
#include <cstring>
#include <json/json.h>

ConfigParser::ConfigParser() {
}

ConfigParser::~ConfigParser() {
}

bool ConfigParser::parse(const std::string& configFile, GatewayConfig& config) {
    // 读取配置文件内容
    std::ifstream ifs(configFile);
    if (!ifs.is_open()) {
        std::cerr << "Failed to open config file: " << configFile << std::endl;
        return false;
    }
    
    std::stringstream ss;
    ss << ifs.rdbuf();
    std::string configContent = ss.str();
    ifs.close();

    // 解析JSON
    Json::Value root;
    Json::Reader reader;
    
    if (!reader.parse(configContent, root)) {
        std::cerr << "Failed to parse config file: " << reader.getFormattedErrorMessages() << std::endl;
        return false;
    }

    // 解析基本配置
    if (root.isMember("tcp_port")) {
        config.tcpPort = root["tcp_port"].asInt();
    } else {
        config.tcpPort = 8888;
    }

    if (root.isMember("udp_port")) {
        config.udpPort = root["udp_port"].asInt();
    } else {
        config.udpPort = 8889;
    }

    if (root.isMember("thread_pool_size")) {
        config.threadPoolSize = root["thread_pool_size"].asInt();
    } else {
        config.threadPoolSize = 8;
    }

    if (root.isMember("tcp_thread_num")) {
        config.tcpThreadNum = root["tcp_thread_num"].asInt();
    } else {
        config.tcpThreadNum = 4;
    }

    if (root.isMember("udp_thread_num")) {
        config.udpThreadNum = root["udp_thread_num"].asInt();
    } else {
        config.udpThreadNum = 4;
    }

    if (root.isMember("max_connections")) {
        config.maxConnections = root["max_connections"].asInt();
    } else {
        config.maxConnections = 100000;
    }

    if (root.isMember("tcp_receive_buffer_size")) {
        config.tcpReceiveBufferSize = root["tcp_receive_buffer_size"].asInt();
    } else {
        config.tcpReceiveBufferSize = 65536;
    }

    if (root.isMember("tcp_send_buffer_size")) {
        config.tcpSendBufferSize = root["tcp_send_buffer_size"].asInt();
    } else {
        config.tcpSendBufferSize = 65536;
    }

    if (root.isMember("udp_receive_buffer_size")) {
        config.udpReceiveBufferSize = root["udp_receive_buffer_size"].asInt();
    } else {
        config.udpReceiveBufferSize = 65536;
    }

    if (root.isMember("udp_send_buffer_size")) {
        config.udpSendBufferSize = root["udp_send_buffer_size"].asInt();
    } else {
        config.udpSendBufferSize = 65536;
    }

    if (root.isMember("log_file")) {
        config.logFile = root["log_file"].asString();
    } else {
        config.logFile = "/var/log/iot_gateway.log";
    }

    if (root.isMember("log_level")) {
        config.logLevel = root["log_level"].asString();
    } else {
        config.logLevel = "INFO";
    }

    if (root.isMember("log_rotation_size")) {
        config.logRotationSize = root["log_rotation_size"].asInt();
    } else {
        config.logRotationSize = 10485760;
    }

    if (root.isMember("log_flush_interval")) {
        config.logFlushInterval = root["log_flush_interval"].asInt();
    } else {
        config.logFlushInterval = 3;
    }

    // 解析协议解析器配置
    if (root.isMember("protocol_parsers")) {
        const Json::Value& protocolParsersValue = root["protocol_parsers"];
        if (protocolParsersValue.isArray()) {
            for (int i = 0; i < protocolParsersValue.size(); ++i) {
                const Json::Value& parserValue = protocolParsersValue[i];
                ProtocolParserConfig parserConfig;
                
                if (parserValue.isMember("vendor")) {
                    parserConfig.vendor = parserValue["vendor"].asString();
                } else {
                    continue;
                }
                
                if (parserValue.isMember("enabled")) {
                    parserConfig.enabled = parserValue["enabled"].asBool();
                } else {
                    parserConfig.enabled = true;
                }
                
                config.protocolParsers.push_back(parserConfig);
            }
        }
    }

    // 解析数据路由配置
    if (root.isMember("data_routes")) {
        const Json::Value& dataRoutesValue = root["data_routes"];
        if (dataRoutesValue.isArray()) {
            for (int i = 0; i < dataRoutesValue.size(); ++i) {
                const Json::Value& routeValue = dataRoutesValue[i];
                DataRouteConfig routeConfig;
                
                if (routeValue.isMember("device_id")) {
                    routeConfig.deviceId = routeValue["device_id"].asString();
                } else {
                    continue;
                }
                
                if (routeValue.isMember("business_module")) {
                    routeConfig.businessModule = routeValue["business_module"].asString();
                } else {
                    continue;
                }
                
                config.dataRoutes.push_back(routeConfig);
            }
        }
    }

    return true;
}
