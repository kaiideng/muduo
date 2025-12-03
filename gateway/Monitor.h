// Copyright 2023, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#ifndef GATEWAY_MONITOR_H
#define GATEWAY_MONITOR_H

#include <muduo/base/Mutex.h>
#include <muduo/base/Atomic.h>
#include <muduo/base/Timestamp.h>
#include <unordered_map>
#include <string>
#include <cstdint>
#include <vector>
#include <nlohmann/json.hpp>

namespace gateway
{

struct ConnectionStats
{
    int64_t totalConnections;
    int64_t activeConnections;
    int64_t newConnectionsPerSecond;
    int64_t closedConnectionsPerSecond;

    ConnectionStats() : totalConnections(0), activeConnections(0),
                       newConnectionsPerSecond(0), closedConnectionsPerSecond(0) {}
};

struct MessageStats
{
    int64_t totalMessages;
    int64_t messagesPerSecond;
    int64_t totalBytes;
    int64_t bytesPerSecond;
    int64_t fragmentedMessages;
    int64_t reassembledMessages;
    int64_t retransmittedFragments;

    MessageStats() : totalMessages(0), messagesPerSecond(0),
                    totalBytes(0), bytesPerSecond(0),
                    fragmentedMessages(0), reassembledMessages(0),
                    retransmittedFragments(0) {}
};

struct ClusterStats
{
    int64_t totalNodes;
    int64_t activeNodes;
    std::unordered_map<std::string, int> nodeLoads;
    std::unordered_map<std::string, bool> nodeStatus;

    ClusterStats() : totalNodes(0), activeNodes(0) {}
};

struct FragmentStats
{
    int64_t totalFragments;
    int64_t fragmentsPerSecond;
    int64_t missingFragments;
    int64_t timeoutFragments;
    int64_t ackedFragments;

    FragmentStats() : totalFragments(0), fragmentsPerSecond(0),
                     missingFragments(0), timeoutFragments(0),
                     ackedFragments(0) {}
};

struct MonitorData
{
    muduo::Timestamp timestamp;
    ConnectionStats connectionStats;
    MessageStats messageStats;
    ClusterStats clusterStats;
    FragmentStats fragmentStats;
    double averageLatency;
    int64_t totalUsers;
    int64_t totalGroups;

    MonitorData() : averageLatency(0.0), totalUsers(0), totalGroups(0) {}

    // 转换为JSON格式
    nlohmann::json toJson() const;
};

class Monitor : noncopyable
{
private:
    typedef std::function<void(const MonitorData& data)> MonitorCallback;

public:
    Monitor(muduo::net::EventLoop* loop, int intervalSeconds = 1);
    ~Monitor();

    // 启动监控
    void start();

    // 停止监控
    void stop();

    // 设置监控回调
    void setMonitorCallback(const MonitorCallback& callback) { callback_ = callback; }

    // 连接统计更新
    void onConnectionEstablished();
    void onConnectionClosed();

    // 消息统计更新
    void onMessageReceived(int64_t messageSize);
    void onMessageSent(int64_t messageSize);
    void onMessageFragmented();
    void onMessageReassembled();

    // 分片统计更新
    void onFragmentSent();
    void onFragmentReceived();
    void onFragmentAcked();
    void onFragmentTimeout();
    void onFragmentMissing();

    // 集群统计更新
    void updateClusterStats(int totalNodes, int activeNodes, const std::unordered_map<std::string, int>& nodeLoads,
                            const std::unordered_map<std::string, bool>& nodeStatus);

    // 用户和组统计更新
    void updateUserGroupStats(int64_t totalUsers, int64_t totalGroups);

    // 延迟统计更新
    void updateLatency(double latency);

    // 获取当前监控数据
    MonitorData getCurrentData() const;

private:
    void onTimer();
    void resetPerSecondStats();

    muduo::net::EventLoop* loop_;
    int intervalSeconds_;
    MonitorCallback callback_;
    muduo::net::TimerId timerId_;

    mutable MutexLock mutex_;
    MonitorData currentData_ GUARDED_BY(mutex_);

    // 每秒统计临时变量
    AtomicInt32 newConnectionsThisSecond_;
    AtomicInt32 closedConnectionsThisSecond_;
    AtomicInt32 messagesThisSecond_;
    AtomicInt32 bytesThisSecond_;
    AtomicInt32 fragmentsThisSecond_;

    // 延迟统计
    AtomicInt64 totalLatency_;
    AtomicInt64 latencyCount_;
};

} // namespace gateway

#endif // GATEWAY_MONITOR_H
