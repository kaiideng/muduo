// Copyright 2023, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include "MessageReassembler.h"
#include <algorithm>

namespace gateway
{

MessageReassembler::MessageReassembler(int64_t messageId, int totalFragments, const MessageCallback& callback)
    : messageId_(messageId),
      totalFragments_(totalFragments),
      receivedFragments_(0),
      callback_(callback),
      lastActivityTime_(muduo::Timestamp::now())
{
    fragments_.reserve(totalFragments);
}

int MessageReassembler::progress() const
{
    if (totalFragments_ == 0)
    {
        return 0;
    }

    return static_cast<int>((static_cast<double>(receivedFragments_) / totalFragments_) * 100);
}

bool MessageReassembler::addFragment(const MessageFragment& fragment, const muduo::Timestamp& receiveTime)
{
    if (fragment.messageId != messageId_)
    {
        return false;
    }

    if (fragment.fragmentIndex < 0 || fragment.fragmentIndex >= totalFragments_)
    {
        return false;
    }

    auto it = fragments_.find(fragment.fragmentIndex);
    if (it != fragments_.end() && it->second.received)
    {
        // 分片已存在，更新接收时间
        it->second.receiveTime = receiveTime;
        lastActivityTime_ = receiveTime;
        return true;
    }

    // 添加新分片
    fragments_.emplace(fragment.fragmentIndex, FragmentInfo(std::move(fragment.data), receiveTime));
    receivedFragments_++;
    lastActivityTime_ = receiveTime;

    // 如果所有分片都已接收，调用回调函数
    if (isComplete())
    {
        Message message = reassemble();
        callback_(message);
    }

    return true;
}

std::vector<int> MessageReassembler::getMissingFragments() const
{
    std::vector<int> missing;

    for (int i = 0; i < totalFragments_; ++i)
    {
        auto it = fragments_.find(i);
        if (it == fragments_.end() || !it->second.received)
        {
            missing.push_back(i);
        }
    }

    return missing;
}

bool MessageReassembler::isFragmentReceived(int fragmentIndex) const
{
    if (fragmentIndex < 0 || fragmentIndex >= totalFragments_)
    {
        return false;
    }

    auto it = fragments_.find(fragmentIndex);
    return it != fragments_.end() && it->second.received;
}

Message MessageReassembler::reassemble() const
{
    if (!isComplete())
    {
        return Message();
    }

    Message message;
    message.header().messageId = messageId_;

    // 重组负载
    std::string payload;
    size_t totalSize = 0;

    // 计算总大小
    for (int i = 0; i < totalFragments_; ++i)
    {
        auto it = fragments_.find(i);
        if (it != fragments_.end() && it->second.received)
        {
            totalSize += it->second.data.size();
        }
    }

    payload.reserve(totalSize);

    // 拼接所有分片
    for (int i = 0; i < totalFragments_; ++i)
    {
        auto it = fragments_.find(i);
        if (it != fragments_.end() && it->second.received)
        {
            payload.append(it->second.data);
        }
    }

    message.setPayload(std::move(payload));
    return message;
}

} // namespace gateway
