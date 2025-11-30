// Copyright 2024, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include "ServiceRegistry.h"
#include "AlarmModule.h"
#include "muduo/base/Logging.h"
#include "muduo/net/EventLoop.h"
#include "muduo/net/InetAddress.h"

#include <iostream>
#include <string>

using namespace muduo;
using namespace muduo::net;

int main(int argc, char* argv[])
{
  LOG_INFO << "ServiceRegistry starting...";

  EventLoop loop;
  InetAddress listenAddr(8888);

  // 创建服务注册中心
  ServiceRegistry registry(&loop, listenAddr);

  // 创建告警模块
  AlarmModule alarmModule(&loop);

  // 设置节点状态变更回调，当节点状态变更时发送告警
  registry.setNodeChangeCallback([&alarmModule](const std::string& nodeId, bool isAlive) {
    std::string alarmInfo;
    if (isAlive)
    {
      alarmInfo = "Node recovered: " + nodeId;
    }
    else
    {
      alarmInfo = "Node down: " + nodeId;
    }
    alarmModule.sendAlarm(alarmInfo);
  });

  // 设置告警回调，模拟告警模块的处理
  alarmModule.setAlarmCallback([](const std::string& alarmInfo) {
    LOG_WARN << "Alarm Module: " << alarmInfo;
    // 这里可以实现实际的告警逻辑，比如发送邮件、短信等
  });

  // 启动服务注册中心
  registry.start();

  LOG_INFO << "ServiceRegistry started on port 8888";

  // 运行事件循环
  loop.loop();

  return 0;
}
