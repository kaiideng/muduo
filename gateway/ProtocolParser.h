#ifndef GATEWAY_PROTOCOL_PARSER_H
#define GATEWAY_PROTOCOL_PARSER_H

#include <string>
#include <unordered_map>
#include <functional>

struct DeviceData {
    std::string deviceId;
    std::string vendor;
    std::string dataType;
    std::string payload;
    muduo::Timestamp receiveTime;
};

class ProtocolParser {
public:
    ProtocolParser();
    ~ProtocolParser();

    bool parse(const std::string& data, DeviceData& deviceData);

private:
    bool parseVendorA(const std::string& data, DeviceData& deviceData);
    bool parseVendorB(const std::string& data, DeviceData& deviceData);
    bool parseVendorC(const std::string& data, DeviceData& deviceData);

    using ParseFunction = std::function<bool(const std::string&, DeviceData&)>;
    std::unordered_map<std::string, ParseFunction> parseFunctions_;
};

#endif // GATEWAY_PROTOCOL_PARSER_H
