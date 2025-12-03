// Copyright 2023, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#ifndef GATEWAY_MESSAGEFRAGMENTER_H
#define GATEWAY_MESSAGEFRAGMENTER_H

#include <vector>
#include <string>
#include <cstdint>
#include "Message.h"

namespace gateway
{

class MessageFragmenter : noncopyable
{
private:
    size_t fragmentSize_;

public:
    explicit MessageFragmenter(size_t fragmentSize = kFragmentSize);
    ~MessageFragmenter() = default;

    // 设置分片大小
    void setFragmentSize(size_t size) { fragmentSize_ = size; }

    // 获取分片大小
    size_t fragmentSize() const { return fragmentSize_; }

    // 将消息分片
    std::vector<MessageFragment> fragmentMessage(const Message& message) const;

    // 将消息分片并序列化为消息对象
    std::vector<Message> fragmentMessageToMessages(const Message& message) const;

private:
    // 计算总分片数
    int calculateTotalFragments(size_t messageSize) const;
};

} // namespace gateway

#endif // GATEWAY_MESSAGEFRAGMENTER_H
