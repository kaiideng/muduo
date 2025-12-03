// Copyright 2023, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include "Monitor.h"
#include <muduo/base/Timestamp.h>
#include <algorithm>

namespace gateway
{

nlohmann::json MonitorData::toJson() const
{
    nlohmann::json j;
    j["timestamp"] = timestamp.toString();
    j["connectionStats"]["totalConnections"] = connectionStats.totalConnections;
    j["connectionStats"]["activeConnections"] = connectionStats.activeConnections;
    j["connectionStats"]["newConnectionsPerSecond"] = connectionStats.newConnectionsPerSecond;
    j["connectionStats"]["closedConnectionsPerSecond"] = connectionStats.closedConnectionsPerSecond;
    j["messageStats"]["totalMessages"] = messageStats.totalMessages;
    j["messageStats"]["messagesPerSecond"] = messageStats.messagesPerSecond;
    j["messageStats"]["totalBytes"] = messageStats.totalBytes;
    j["messageStats"]["bytesPerSecond"] = messageStats.bytesPerSecond;
    j["messageStats"]["fragmentedMessages"] = messageStats.fragmentedMessages;
    j["messageStats"]["reassembledMessages"] = messageStats.reassembledMessages;
    j["messageStats"]["retransmittedFragments"] = messageStats.retransmittedFragments;
    j["clusterStats"]["totalNodes"] = clusterStats.totalNodes;
    j["clusterStats"]["activeNodes"] = clusterStats.activeNodes;
    j["clusterStats"]["nodeLoads"] = clusterStats.nodeLoads;
    j["clusterStats"]["nodeStatus"] = clusterStats.nodeStatus;
    j["fragmentStats"]["totalFragments"] = fragmentStats.totalFragments;
    j["fragmentStats"]["fragmentsPerSecond"] = fragmentStats.fragmentsPerSecond;
    j["fragmentStats"]["missingFragments"] = fragmentStats.missingFragments;
    j["fragmentStats"]["timeoutFragments"] = fragmentStats.timeoutFragments;
    j["fragmentStats"]["ackedFragments"] = fragmentStats.ackedFragments;
    j["averageLatency"] = averageLatency;
    j["totalUsers"] = totalUsers;
    j["totalGroups"] = totalGroups;
    return j;
}

Monitor::Monitor(muduo::net::EventLoop* loop, int intervalSeconds)
    : loop_(loop),
      intervalSeconds_(intervalSeconds),
      newConnectionsThisSecond_(0),
      closedConnectionsThisSecond_(0),
      messagesThisSecond_(0),
      bytesThisSecond_(0),
      fragmentsThisSecond_(0),
      totalLatency_(0),
      latencyCount_(0)
{
}

Monitor::~Monitor()
{
    stop();
}

void Monitor::start()
{
    if (timerId_.valid())
    {
        return;
    }

    timerId_ = loop_->runEvery(intervalSeconds_, std::bind(&Monitor::onTimer, this));
}

void Monitor::stop()
{
    if (timerId_.valid())
    {
        loop_->cancel(timerId_);
        timerId_.invalidate();
    }
}

void Monitor::onConnectionEstablished()
{
    MutexLockGuard lock(mutex_);
    currentData_.connectionStats.totalConnections++;
    currentData_.connectionStats.activeConnections++;
    newConnectionsThisSecond_.increment();
}

void Monitor::onConnectionClosed()
{
    MutexLockGuard lock(mutex_);
    if (currentData_.connectionStats.activeConnections > 0)
    {
        currentData_.connectionStats.activeConnections--;
    }
    closedConnectionsThisSecond_.increment();
}

void Monitor::onMessageReceived(int64_t messageSize)
{
    MutexLockGuard lock(mutex_);
    currentData_.messageStats.totalMessages++;
    currentData_.messageStats.totalBytes += messageSize;
    messagesThisSecond_.increment();
    bytesThisSecond_.increment(messageSize);
}

void Monitor::onMessageSent(int64_t messageSize)
{
    // 消息发送统计可以在这里添加
}

void Monitor::onMessageFragmented()
{
    MutexLockGuard lock(mutex_);
    currentData_.messageStats.fragmentedMessages++;
}

void Monitor::onMessageReassembled()
{
    MutexLockGuard lock(mutex_);
    currentData_.messageStats.reassembledMessages++;
}

void Monitor::onFragmentSent()
{
    MutexLockGuard lock(mutex_);
    currentData_.fragmentStats.totalFragments++;
    fragmentsThisSecond_.increment();
}

void Monitor::onFragmentReceived()
{
    // 分片接收统计可以在这里添加
}

void Monitor::onFragmentAcked()
{
    MutexLockGuard lock(mutex_);
    currentData_.fragmentStats.ackedFragments++;
}

void Monitor::onFragmentTimeout()
{
    MutexLockGuard lock(mutex_);
    currentData_.fragmentStats.timeoutFragments++;
    currentData_.messageStats.retransmittedFragments++;
}

void Monitor::onFragmentMissing()
{
    MutexLockGuard lock(mutex_);
    currentData_.fragmentStats.missingFragments++;
}

void Monitor::updateClusterStats(int totalNodes, int activeNodes, const std::unordered_map<std::string, int>& nodeLoads,
                                const std::unordered_map<std::string, bool>& nodeStatus)
{
    MutexLockGuard lock(mutex_);
    currentData_.clusterStats.totalNodes = totalNodes;
    currentData_.clusterStats.activeNodes = activeNodes;
    currentData_.clusterStats.nodeLoads = nodeLoads;
    currentData_.clusterStats.nodeStatus = nodeStatus;
}

void Monitor::updateUserGroupStats(int64_t totalUsers, int64_t totalGroups)
{
    MutexLockGuard lock(mutex_);
    currentData_.totalUsers = totalUsers;
    currentData_.totalGroups = totalGroups;
}

void Monitor::updateLatency(double latency)
{
    totalLatency_.increment(static_cast<int64_t>(latency * 1000)); // 转换为微秒
    latencyCount_.increment();
}

MonitorData Monitor::getCurrentData() const
{
    MutexLockGuard lock(mutex_);
    return currentData_;
}

void Monitor::onTimer()
{
    MutexLockGuard lock(mutex_);

    // 更新时间戳
    currentData_.timestamp = muduo::Timestamp::now();

    // 更新每秒统计数据
    currentData_.connectionStats.newConnectionsPerSecond = newConnectionsThisSecond_.get();
    currentData_.connectionStats.closedConnectionsPerSecond = closedConnectionsThisSecond_.get();
    currentData_.messageStats.messagesPerSecond = messagesThisSecond_.get();
    currentData_.messageStats.bytesPerSecond = bytesThisSecond_.get();
    currentData_.fragmentStats.fragmentsPerSecond = fragmentsThisSecond_.get();

    // 更新平均延迟
    if (latencyCount_.get() > 0)
    {
        currentData_.averageLatency = static_cast<double>(totalLatency_.get()) / latencyCount_.get() / 1000.0; // 转换为毫秒
    }

    // 调用监控回调
    if (callback_)
    {
        callback_(currentData_);
    }

    // 重置每秒统计数据
    resetPerSecondStats();
}

void Monitor::resetPerSecondStats()
{
    newConnectionsThisSecond_.set(0);
    closedConnectionsThisSecond_.set(0);
    messagesThisSecond_.set(0);
    bytesThisSecond_.set(0);
    fragmentsThisSecond_.set(0);
}

} // namespace gateway
