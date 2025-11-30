#ifndef GATEWAY_CONFIG_PARSER_H
#define GATEWAY_CONFIG_PARSER_H

#include <string>
#include <vector>
#include <unordered_map>

struct ProtocolParserConfig {
    std::string vendor;
    bool enabled;
};

struct DataRouteConfig {
    std::string deviceId;
    std::string businessModule;
};

struct GatewayConfig {
    int tcpPort; 
    int udpPort; 
    int threadPoolSize; 
    int tcpThreadNum; 
    int udpThreadNum; 
    int maxConnections; 
    int tcpReceiveBufferSize; 
    int tcpSendBufferSize; 
    int udpReceiveBufferSize; 
    int udpSendBufferSize; 
    std::string logFile; 
    std::string logLevel; 
    int logRotationSize; 
    int logFlushInterval; 
    std::vector<ProtocolParserConfig> protocolParsers; 
    std::vector<DataRouteConfig> dataRoutes; 
};

class ConfigParser {
public:
    ConfigParser();
    ~ConfigParser();

    bool parse(const std::string& configFile, GatewayConfig& config);

private:
    bool parseProtocolParsers(const void* jsonValue, std::vector<ProtocolParserConfig>& protocolParsers);
    bool parseDataRoutes(const void* jsonValue, std::vector<DataRouteConfig>& dataRoutes);
};

#endif // GATEWAY_CONFIG_PARSER_H
