// Copyright (c) 2024 Vehicle Message Broker Project
// Use of this source code is governed by a BSD-style license

#include "MessagePriorityScheduler.h"
#include "muduo/base/Logging.h"
#include "muduo/net/EventLoop.h"
#include "muduo/net/Timer.h"
#include <iostream>

using namespace muduo;
using namespace muduo::net;

MessagePriorityScheduler::MessagePriorityScheduler(EventLoop* loop, const SendMessageCallback& callback)
  : loop_(CHECK_NOTNULL(loop)),
    sendMessageCallback_(callback),
    running_(false)
{
  LOG_INFO << "MessagePriorityScheduler::MessagePriorityScheduler";
}

MessagePriorityScheduler::~MessagePriorityScheduler()
{
  LOG_INFO << "MessagePriorityScheduler::~MessagePriorityScheduler";
  stop();
}

void MessagePriorityScheduler::addMessageTask(const std::string& terminalId, 
                                                const std::string& message, 
                                                MessagePriority priority)
{
  MessageTask task;
  task.terminalId = terminalId;
  task.message = message;
  task.priority = priority;
  task.enqueueTime = Timestamp::now();
  
  { 
    MutexLockGuard lock(mutex_);
    priorityQueue_.push(task);
  }
  
  LOG_DEBUG << "Added message task to terminal: " << terminalId 
            << " Priority: " << priority 
            << " Queue size: " << priorityQueue_.size();
}

void MessagePriorityScheduler::start()
{
  if (!running_)
  {
    running_ = true;
    
    // 定时调度消息，每1ms检查一次队列
    timerId_ = loop_->runEvery(0.001, std::bind(&MessagePriorityScheduler::schedule, this));
    
    LOG_INFO << "MessagePriorityScheduler started";
  }
}

void MessagePriorityScheduler::stop()
{
  if (running_)
  {
    running_ = false;
    loop_->cancel(timerId_);
    
    // 清空队列
    { 
      MutexLockGuard lock(mutex_);
      while (!priorityQueue_.empty())
      {
        priorityQueue_.pop();
      }
    }
    
    LOG_INFO << "MessagePriorityScheduler stopped";
  }
}

std::vector<int> MessagePriorityScheduler::getQueueSizes() const
{
  std::vector<int> sizes(4, 0);  // 4个优先级
  
  { 
    MutexLockGuard lock(mutex_);
    
    // 复制队列以便统计
    auto queueCopy = priorityQueue_;
    
    while (!queueCopy.empty())
    {
      const MessageTask& task = queueCopy.top();
      sizes[task.priority]++;
      queueCopy.pop();
    }
  }
  
  return sizes;
}

void MessagePriorityScheduler::schedule()
{
  if (!running_)
  {
    return;
  }
  
  MessageTask task;
  bool hasTask = false;
  
  // 从优先级队列中获取最高优先级的任务
  { 
    MutexLockGuard lock(mutex_);
    
    if (!priorityQueue_.empty())
    {
      task = priorityQueue_.top();
      priorityQueue_.pop();
      hasTask = true;
    }
  }
  
  if (hasTask)
  {
    // 计算消息延迟
    double delay = Timestamp::now().microSecondsSinceEpoch() - 
                   task.enqueueTime.microSecondsSinceEpoch();
    delay /= 1000;  // 转换为毫秒
    
    LOG_DEBUG << "Sending message to terminal: " << task.terminalId 
              << " Priority: " << task.priority 
              << " Delay: " << delay << "ms";
    
    // 检查延迟是否符合要求
    if (task.priority == kEmergency && delay > 50)
    {
      LOG_WARN << "Emergency message delay exceeds 50ms: " << delay << "ms";
    }
    else if (task.priority == kNormal && delay > 200)
    {
      LOG_WARN << "Normal message delay exceeds 200ms: " << delay << "ms";
    }
    
    // 执行消息发送
    sendMessageCallback_(task.terminalId, task.message);
  }
}
