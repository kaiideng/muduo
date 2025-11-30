#include "DataRouter.h"
#include <muduo/base/Logging.h>

DataRouter::DataRouter() : threadPool_("DataRouterThreadPool") {
    threadPool_.start(8);
}

DataRouter::~DataRouter() {
    threadPool_.stop();
}

void DataRouter::route(const DeviceData& deviceData) {
    auto it = routeMap_.find(deviceData.deviceId);
    if (it != routeMap_.end()) {
        threadPool_.run(std::bind(it->second, deviceData));
    } else {
        threadPool_.run(std::bind(&DataRouter::defaultRoute, this, deviceData));
    }
}

void DataRouter::registerRoute(const std::string& deviceId, const RouteFunction& func) {
    routeMap_[deviceId] = func;
    LOG_INFO << "Route registered for device: " << deviceId;
}

void DataRouter::unregisterRoute(const std::string& deviceId) {
    auto it = routeMap_.find(deviceId);
    if (it != routeMap_.end()) {
        routeMap_.erase(it);
        LOG_INFO << "Route unregistered for device: " << deviceId;
    }
}

void DataRouter::defaultRoute(const DeviceData& deviceData) {
    LOG_WARN << "No route registered for device: " << deviceData.deviceId << ", data type: " << deviceData.dataType;
    // 这里可以实现默认的路由逻辑，比如存储到数据库或者转发到默认的业务模块
}
