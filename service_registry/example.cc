// Copyright 2023, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include "ServiceRegistry.h"
#include "muduo/base/Logging.h"
#include "muduo/net/EventLoop.h"
#include <iostream>
#include <thread>
#include <chrono>

using namespace service_registry;
using namespace muduo;
using namespace muduo::net;

void onStatusChange(const ServiceNodePtr& node, NodeStatus oldStatus, NodeStatus newStatus)
{
    LOG_INFO << "Status change callback: " << node->serviceName() << " at " << node->address().toIpPort()
             << ", old: " << NodeStatusToString(oldStatus) << ", new: " << NodeStatusToString(newStatus);
}

void onAlarm(const ServiceNodePtr& node)
{
    LOG_ERROR << "Alarm callback: Node " << node->serviceName() << " at " << node->address().toIpPort()
              << " is " << NodeStatusToString(node->status());
}

int main(int argc, char* argv[])
{
    Logger::setLogLevel(Logger::DEBUG);
    
    EventLoop loop;
    
    // Create service registry with 3s heartbeat interval and 3 max retries
    ServiceRegistry registry(&loop, 3.0, 3);
    registry.setStatusChangeCallback(onStatusChange);
    registry.setAlarmCallback(onAlarm);
    
    // Register some example service nodes
    registry.registerServiceNode("UserService", InetAddress("127.0.0.1", 8001));
    registry.registerServiceNode("OrderService", InetAddress("127.0.0.1", 8002));
    registry.registerServiceNode("ProductService", InetAddress("127.0.0.1", 8003));
    registry.registerServiceNode("PaymentService", InetAddress("127.0.0.1", 8004));
    
    // Start a thread to periodically query service status
    std::thread queryThread([&registry]() {
        while (true)
        {
            std::this_thread::sleep_for(std::chrono::seconds(10));
            
            LOG_INFO << "=== Querying service status ===";
            
            // Get all service nodes
            auto allNodes = registry.getAllServiceNodes();
            LOG_INFO << "Total nodes: " << allNodes.size();
            
            for (const auto& node : allNodes)
            {
                LOG_INFO << "  " << node->serviceName() << " at " << node->address().toIpPort()
                         << ", status: " << NodeStatusToString(node->status())
                         << ", last heartbeat: " << node->lastHeartbeatTime().toString();
            }
            
            // Get specific service nodes
            auto userNodes = registry.getServiceNodes("UserService");
            LOG_INFO << "UserService nodes: " << userNodes.size();
        }
    });
    
    // Run the event loop
    loop.loop();
    
    queryThread.join();
    
    return 0;
}
