// Copyright 2024, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#ifndef MUDUO_EXAMPLES_SERVICE_REGISTRY_ALARMMODULE_H
#define MUDUO_EXAMPLES_SERVICE_REGISTRY_ALARMMODULE_H

#include "muduo/base/noncopyable.h"
#include "muduo/net/EventLoop.h"

#include <string>
#include <functional>

namespace muduo
{
namespace net
{

class AlarmModule : noncopyable
{
 public:
  using AlarmCallback = std::function<void(const std::string& alarmInfo)>;

  explicit AlarmModule(EventLoop* loop);
  ~AlarmModule();

  // 发送告警信息
  void sendAlarm(const std::string& alarmInfo);
  // 设置告警回调（用于模拟告警模块）
  void setAlarmCallback(AlarmCallback cb);

 private:
  // 处理告警信息
  void handleAlarm(const std::string& alarmInfo);

  EventLoop* loop_;
  AlarmCallback alarmCallback_;
};

}  // namespace net
}  // namespace muduo

#endif  // MUDUO_EXAMPLES_SERVICE_REGISTRY_ALARMMODULE_H
