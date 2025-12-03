// Copyright 2023, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include "MessageFragmenter.h"

namespace gateway
{

MessageFragmenter::MessageFragmenter(size_t fragmentSize)
    : fragmentSize_(fragmentSize)
{
}

std::vector<MessageFragment> MessageFragmenter::fragmentMessage(const Message& message) const
{
    std::vector<MessageFragment> fragments;

    const std::string& payload = message.payload();
    size_t messageSize = payload.size();

    if (messageSize == 0)
    {
        return fragments;
    }

    int totalFragments = calculateTotalFragments(messageSize);

    for (int i = 0; i < totalFragments; ++i)
    {
        MessageFragment fragment;
        fragment.messageId = message.header().messageId;
        fragment.fragmentIndex = i;
        fragment.totalFragments = totalFragments;

        size_t start = i * fragmentSize_;
        size_t end = std::min(start + fragmentSize_, messageSize);
        fragment.fragmentSize = static_cast<int>(end - start);
        fragment.data.assign(payload.data() + start, fragment.fragmentSize);

        fragments.push_back(std::move(fragment));
    }

    return fragments;
}

std::vector<Message> MessageFragmenter::fragmentMessageToMessages(const Message& message) const
{
    std::vector<Message> fragmentMessages;

    const std::string& payload = message.payload();
    size_t messageSize = payload.size();

    if (messageSize == 0)
    {
        return fragmentMessages;
    }

    int totalFragments = calculateTotalFragments(messageSize);

    for (int i = 0; i < totalFragments; ++i)
    {
        MessageFragment fragment;
        fragment.messageId = message.header().messageId;
        fragment.fragmentIndex = i;
        fragment.totalFragments = totalFragments;

        size_t start = i * fragmentSize_;
        size_t end = std::min(start + fragmentSize_, messageSize);
        fragment.fragmentSize = static_cast<int>(end - start);
        fragment.data.assign(payload.data() + start, fragment.fragmentSize);

        // 创建分片消息
        Message fragmentMsg(MessageType::kFragment);
        fragmentMsg.header().messageId = message.header().messageId;
        fragmentMsg.header().timestamp = message.header().timestamp;

        // 序列化分片到负载
        std::string fragmentData;
        serializeFragment(fragment, &fragmentData);
        fragmentMsg.setPayload(std::move(fragmentData));

        fragmentMessages.push_back(std::move(fragmentMsg));
    }

    return fragmentMessages;
}

int MessageFragmenter::calculateTotalFragments(size_t messageSize) const
{
    if (messageSize == 0)
    {
        return 0;
    }

    int totalFragments = static_cast<int>(messageSize / fragmentSize_);
    if (messageSize % fragmentSize_ != 0)
    {
        totalFragments++;
    }

    return totalFragments;
}

} // namespace gateway
