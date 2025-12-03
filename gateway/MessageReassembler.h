// Copyright 2023, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#ifndef GATEWAY_MESSAGEREASSEMBLER_H
#define GATEWAY_MESSAGEREASSEMBLER_H

#include <muduo/base/Mutex.h>
#include <muduo/base/Timestamp.h>
#include <unordered_map>
#include <vector>
#include <string>
#include <cstdint>
#include <functional>
#include "Message.h"

namespace gateway
{

class MessageReassembler : noncopyable
{
private:
    struct FragmentInfo
    {
        std::string data;
        bool received;
        muduo::Timestamp receiveTime;

        FragmentInfo() : received(false) {}
        FragmentInfo(std::string&& d, const muduo::Timestamp& t)
            : data(std::move(d)), received(true), receiveTime(t) {}
    };

    typedef std::unordered_map<int, FragmentInfo> FragmentMap;

public:
    typedef std::function<void(const Message& message)> MessageCallback;

    MessageReassembler(int64_t messageId, int totalFragments, const MessageCallback& callback);
    ~MessageReassembler() = default;

    // 获取消息ID
    int64_t messageId() const { return messageId_; }

    // 获取总分片数
    int totalFragments() const { return totalFragments_; }

    // 获取已接收分片数
    int receivedFragments() const { return receivedFragments_; }

    // 获取重组进度（0-100）
    int progress() const;

    // 检查是否完成重组
    bool isComplete() const { return receivedFragments_ == totalFragments_; }

    // 添加分片
    bool addFragment(const MessageFragment& fragment, const muduo::Timestamp& receiveTime);

    // 获取缺失的分片索引
    std::vector<int> getMissingFragments() const;

    // 检查分片是否已接收
    bool isFragmentReceived(int fragmentIndex) const;

    // 获取最后活动时间
    muduo::Timestamp lastActivityTime() const { return lastActivityTime_; }

    // 重组消息（仅当完成时有效）
    Message reassemble() const;

private:
    int64_t messageId_;
    int totalFragments_;
    int receivedFragments_;
    MessageCallback callback_;
    FragmentMap fragments_;
    muduo::Timestamp lastActivityTime_;
};

} // namespace gateway

#endif // GATEWAY_MESSAGEREASSEMBLER_H
