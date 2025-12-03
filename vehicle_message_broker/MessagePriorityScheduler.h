// Copyright (c) 2024 Vehicle Message Broker Project
// Use of this source code is governed by a BSD-style license

#ifndef MESSAGE_PRIORITY_SCHEDULER_H
#define MESSAGE_PRIORITY_SCHEDULER_H

#include "VehicleMessageBroker.h"
#include "muduo/base/Mutex.h"
#include "muduo/net/EventLoop.h"
#include <queue>
#include <functional>
#include <vector>

namespace muduo
{
namespace net
{

// 消息任务结构体
struct MessageTask
{
  std::string terminalId;      // 目标终端ID
  std::string message;          // 消息内容
  MessagePriority priority;     // 消息优先级
  Timestamp enqueueTime;        // 入队时间
};

// 比较函数，用于优先级队列排序
struct CompareMessageTask
{
  bool operator()(const MessageTask& lhs, const MessageTask& rhs)
  {
    // 优先级数值越小，优先级越高
    if (lhs.priority != rhs.priority)
    {
      return lhs.priority > rhs.priority;
    }
    
    // 优先级相同的情况下，入队时间早的先处理
    return lhs.enqueueTime > rhs.enqueueTime;
  }
};

class MessagePriorityScheduler : noncopyable
{
public:
  typedef std::function<void(const std::string&, const std::string&)> SendMessageCallback;
  
  MessagePriorityScheduler(EventLoop* loop, const SendMessageCallback& callback);
  
  ~MessagePriorityScheduler();
  
  // 添加消息任务到调度器
  void addMessageTask(const std::string& terminalId, 
                       const std::string& message, 
                       MessagePriority priority = kNormal);
  
  // 启动调度器
  void start();
  
  // 停止调度器
  void stop();
  
  // 获取每个优先级队列的大小
  std::vector<int> getQueueSizes() const;
  
  // 获取调度器状态
  bool isRunning() const { return running_; }
  
private:
  // 调度任务
  void schedule();
  
  EventLoop* loop_;                              // 事件循环
  SendMessageCallback sendMessageCallback_;      // 发送消息回调
  
  // 优先级队列（线程安全）
  mutable MutexLock mutex_;
  std::priority_queue<MessageTask, std::vector<MessageTask>, CompareMessageTask> priorityQueue_;
  
  bool running_;                                   // 调度器运行状态
  
  // 定时器相关
  TimerId timerId_;
};

}  // namespace net
}  // namespace muduo

#endif  // MESSAGE_PRIORITY_SCHEDULER_H
