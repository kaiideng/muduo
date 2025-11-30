#include "ProtocolParser.h"
#include <muduo/base/Timestamp.h>
#include <cstring>

ProtocolParser::ProtocolParser() {
    parseFunctions_["VendorA"] = std::bind(&ProtocolParser::parseVendorA, this, std::placeholders::_1, std::placeholders::_2);
    parseFunctions_["VendorB"] = std::bind(&ProtocolParser::parseVendorB, this, std::placeholders::_1, std::placeholders::_2);
    parseFunctions_["VendorC"] = std::bind(&ProtocolParser::parseVendorC, this, std::placeholders::_1, std::placeholders::_2);
}

ProtocolParser::~ProtocolParser() {
}

bool ProtocolParser::parse(const std::string& data, DeviceData& deviceData) {
    if (data.empty()) {
        return false;
    }

    // 简单的协议头检测，实际项目中应该更复杂
    if (data.size() >= 4 && strncmp(data.c_str(), "VA", 2) == 0) {
        return parseVendorA(data, deviceData);
    } else if (data.size() >= 4 && strncmp(data.c_str(), "VB", 2) == 0) {
        return parseVendorB(data, deviceData);
    } else if (data.size() >= 4 && strncmp(data.c_str(), "VC", 2) == 0) {
        return parseVendorC(data, deviceData);
    } else {
        // 未知协议
        return false;
    }
}

bool ProtocolParser::parseVendorA(const std::string& data, DeviceData& deviceData) {
    // VendorA 协议格式：VA + 设备ID(8字节) + 数据类型(2字节) + 负载长度(4字节) + 负载
    if (data.size() < 2 + 8 + 2 + 4) {
        return false;
    }

    deviceData.vendor = "VendorA";
    deviceData.deviceId = data.substr(2, 8);
    deviceData.dataType = data.substr(10, 2);
    
    uint32_t payloadLength = 0;
    memcpy(&payloadLength, data.c_str() + 12, sizeof(payloadLength));
    payloadLength = ntohl(payloadLength);

    if (data.size() < 16 + payloadLength) {
        return false;
    }

    deviceData.payload = data.substr(16, payloadLength);
    deviceData.receiveTime = muduo::Timestamp::now();

    return true;
}

bool ProtocolParser::parseVendorB(const std::string& data, DeviceData& deviceData) {
    // VendorB 协议格式：VB + 数据类型(1字节) + 设备ID(10字节) + 负载
    if (data.size() < 2 + 1 + 10) {
        return false;
    }

    deviceData.vendor = "VendorB";
    deviceData.dataType = data.substr(2, 1);
    deviceData.deviceId = data.substr(3, 10);
    deviceData.payload = data.substr(13);
    deviceData.receiveTime = muduo::Timestamp::now();

    return true;
}

bool ProtocolParser::parseVendorC(const std::string& data, DeviceData& deviceData) {
    // VendorC 协议格式：VC + 设备ID(6字节) + 数据类型(3字节) + 负载长度(2字节) + 负载
    if (data.size() < 2 + 6 + 3 + 2) {
        return false;
    }

    deviceData.vendor = "VendorC";
    deviceData.deviceId = data.substr(2, 6);
    deviceData.dataType = data.substr(8, 3);
    
    uint16_t payloadLength = 0;
    memcpy(&payloadLength, data.c_str() + 11, sizeof(payloadLength));
    payloadLength = ntohs(payloadLength);

    if (data.size() < 13 + payloadLength) {
        return false;
    }

    deviceData.payload = data.substr(13, payloadLength);
    deviceData.receiveTime = muduo::Timestamp::now();

    return true;
}
