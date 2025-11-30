#ifndef GATEWAY_DATA_ROUTER_H
#define GATEWAY_DATA_ROUTER_H

#include <string>
#include <unordered_map>
#include <functional>
#include <muduo/base/ThreadPool.h>
#include "ProtocolParser.h"

class DataRouter {
public:
    DataRouter();
    ~DataRouter();

    void route(const DeviceData& deviceData);

    using RouteFunction = std::function<void(const DeviceData&)>;
    void registerRoute(const std::string& deviceId, const RouteFunction& func);
    void unregisterRoute(const std::string& deviceId);

private:
    void defaultRoute(const DeviceData& deviceData);

    std::unordered_map<std::string, RouteFunction> routeMap_;
    muduo::base::ThreadPool threadPool_;
};

#endif // GATEWAY_DATA_ROUTER_H
