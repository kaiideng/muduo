// Copyright 2024, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include "AlarmModule.h"
#include "muduo/base/Logging.h"

using namespace muduo;
using namespace muduo::net;

AlarmModule::AlarmModule(EventLoop* loop)
  : loop_(loop)
{
}

AlarmModule::~AlarmModule()
{
}

void AlarmModule::sendAlarm(const std::string& alarmInfo)
{
  // 异步发送告警信息
  loop_->queueInLoop(std::bind(&AlarmModule::handleAlarm, this, alarmInfo));
}

void AlarmModule::setAlarmCallback(AlarmCallback cb)
{
  alarmCallback_ = std::move(cb);
}

void AlarmModule::handleAlarm(const std::string& alarmInfo)
{
  if (alarmCallback_)
  {
    alarmCallback_(alarmInfo);
  }
  else
  {
    // 默认处理：打印告警信息
    LOG_WARN << "Alarm: " << alarmInfo;
  }
}
