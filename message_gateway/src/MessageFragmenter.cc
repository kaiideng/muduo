// Copyright 2024, Message Gateway Team. All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include "MessageFragmenter.h"
#include "muduo/base/CurrentThread.h"
#include "muduo/base/Timestamp.h"
#include <cstdint>
#include <cstring>
#include <random>

namespace message_gateway {

MessageFragmenter::MessageFragmenter(MessageGatewayServer* server)
    : server_(server) {
}

MessageFragmenter::~MessageFragmenter() {
}

std::vector<std::string> MessageFragmenter::fragmentMessage(const std::string& message, uint32_t fragmentSize) {
  std::vector<std::string> fragments;

  if (message.empty()) {
    return fragments;
  }

  uint64_t messageId = generateMessageId();
  uint64_t totalMessageSize = message.size();
  uint32_t totalFragments = (totalMessageSize + fragmentSize - 1) / fragmentSize;

  for (uint32_t fragmentId = 0; fragmentId < totalFragments; fragmentId++) {
    uint32_t startOffset = fragmentId * fragmentSize;
    uint32_t endOffset = std::min(startOffset + fragmentSize, static_cast<uint32_t>(totalMessageSize));
    uint32_t currentFragmentSize = endOffset - startOffset;
    bool isLastFragment = (fragmentId == totalFragments - 1);

    MessageFragmentHeader header;
    header.messageId = messageId;
    header.fragmentId = fragmentId;
    header.totalFragments = totalFragments;
    header.fragmentSize = currentFragmentSize;
    header.totalMessageSize = totalMessageSize;
    header.isLastFragment = isLastFragment ? 1 : 0;

    std::string fragmentData = message.substr(startOffset, currentFragmentSize);
    header.checksum = calculateChecksum(fragmentData);

    std::string serializedHeader = serializeFragmentHeader(header);
    std::string fullFragment = serializedHeader + fragmentData;

    fragments.push_back(fullFragment);
  }

  return fragments;
}

std::string MessageFragmenter::reassembleMessage(const std::string& fragment, const muduo::net::TcpConnectionPtr& conn) {
  if (fragment.size() < sizeof(MessageFragmentHeader)) {
    // 分片大小不足，无法解析头部
    return "";
  }

  // 解析分片头部
  MessageFragmentHeader header = deserializeFragmentHeader(fragment.substr(0, sizeof(MessageFragmentHeader)));

  // 验证校验和
  std::string fragmentData = fragment.substr(sizeof(MessageFragmentHeader));
  if (header.checksum != calculateChecksum(fragmentData)) {
    // 校验和不匹配，丢弃该分片
    return "";
  }

  std::lock_guard<std::mutex> lock(mutex_);

  std::string connId = conn->name();
  auto& connContexts = connIdToReassemblyContexts_[connId];
  auto& context = connContexts[header.messageId];

  // 初始化重组上下文
  if (context.receivedCount == 0) {
    context.messageId = header.messageId;
    context.totalMessageSize = header.totalMessageSize;
    context.totalFragments = header.totalFragments;
    context.fragments.resize(header.totalFragments);
    context.receivedFlags.resize(header.totalFragments, false);
    context.receivedCount = 0;
  }

  // 更新最后活动时间
  context.lastActivityTime = muduo::Timestamp::now();

  // 如果该分片已经接收过，直接返回
  if (context.receivedFlags[header.fragmentId]) {
    return "";
  }

  // 存储分片数据
  context.fragments[header.fragmentId] = fragmentData;
  context.receivedFlags[header.fragmentId] = true;
  context.receivedCount++;

  // 检查是否所有分片都已接收
  if (context.receivedCount == context.totalFragments) {
    // 重组完整消息
    std::string fullMessage;
    fullMessage.reserve(context.totalMessageSize);

    for (const auto& frag : context.fragments) {
      fullMessage += frag;
    }

    // 清理重组上下文
    connContexts.erase(header.messageId);
    if (connContexts.empty()) {
      connIdToReassemblyContexts_.erase(connId);
    }

    return fullMessage;
  }

  // 尚未重组完成
  return "";
}

std::string MessageFragmenter::getReassemblyStatus(uint64_t messageId, const muduo::net::TcpConnectionPtr& conn) {
  std::lock_guard<std::mutex> lock(mutex_);

  std::string connId = conn->name();
  auto connIt = connIdToReassemblyContexts_.find(connId);
  if (connIt == connIdToReassemblyContexts_.end()) {
    return "";
  }

  auto contextIt = connIt->second.find(messageId);
  if (contextIt == connIt->second.end()) {
    return "";
  }

  const auto& context = contextIt->second;
  char status[1024];
  snprintf(status, sizeof(status), "MessageId: %lu, TotalSize: %lu, TotalFragments: %u, ReceivedFragments: %u",
           context.messageId, context.totalMessageSize, context.totalFragments, context.receivedCount);

  return std::string(status);
}

void MessageFragmenter::cleanTimeoutContexts(int timeout) {
  std::lock_guard<std::mutex> lock(mutex_);

  muduo::Timestamp now = muduo::Timestamp::now();
  std::vector<std::string> connIdsToErase;

  for (auto& connEntry : connIdToReassemblyContexts_) {
    const std::string& connId = connEntry.first;
    auto& contextMap = connEntry.second;
    std::vector<uint64_t> messageIdsToErase;

    for (auto& contextEntry : contextMap) {
      uint64_t messageId = contextEntry.first;
      const auto& context = contextEntry.second;

      // 计算超时时间
      double elapsed = muduo::timeDifference(now, context.lastActivityTime);
      if (elapsed > timeout) {
        messageIdsToErase.push_back(messageId);
      }
    }

    // 移除超时的消息重组上下文
    for (uint64_t messageId : messageIdsToErase) {
      contextMap.erase(messageId);
    }

    // 如果该连接的所有重组上下文都已移除，移除该连接
    if (contextMap.empty()) {
      connIdsToErase.push_back(connId);
    }
  }

  // 移除所有上下文都已清空的连接
  for (const std::string& connId : connIdsToErase) {
    connIdToReassemblyContexts_.erase(connId);
  }
}

uint64_t MessageFragmenter::generateMessageId() {
  static std::random_device rd;
  static std::mt19937_64 gen(rd());
  static std::uniform_int_distribution<uint64_t> dis(1, UINT64_MAX);

  return dis(gen);
}

uint32_t MessageFragmenter::calculateChecksum(const std::string& data) {
  uint32_t checksum = 0;
  for (char c : data) {
    checksum += static_cast<uint8_t>(c);
  }
  return checksum;
}

std::string MessageFragmenter::serializeFragmentHeader(const MessageFragmentHeader& header) {
  std::string serialized(sizeof(MessageFragmentHeader), 0);
  char* ptr = const_cast<char*>(serialized.data());

  memcpy(ptr, &header.messageId, sizeof(header.messageId));
  ptr += sizeof(header.messageId);

  memcpy(ptr, &header.fragmentId, sizeof(header.fragmentId));
  ptr += sizeof(header.fragmentId);

  memcpy(ptr, &header.totalFragments, sizeof(header.totalFragments));
  ptr += sizeof(header.totalFragments);

  memcpy(ptr, &header.fragmentSize, sizeof(header.fragmentSize));
  ptr += sizeof(header.fragmentSize);

  memcpy(ptr, &header.totalMessageSize, sizeof(header.totalMessageSize));
  ptr += sizeof(header.totalMessageSize);

  memcpy(ptr, &header.isLastFragment, sizeof(header.isLastFragment));
  ptr += sizeof(header.isLastFragment);

  memcpy(ptr, &header.checksum, sizeof(header.checksum));

  return serialized;
}

MessageFragmentHeader MessageFragmenter::deserializeFragmentHeader(const std::string& data) {
  MessageFragmentHeader header;
  const char* ptr = data.data();

  memcpy(&header.messageId, ptr, sizeof(header.messageId));
  ptr += sizeof(header.messageId);

  memcpy(&header.fragmentId, ptr, sizeof(header.fragmentId));
  ptr += sizeof(header.fragmentId);

  memcpy(&header.totalFragments, ptr, sizeof(header.totalFragments));
  ptr += sizeof(header.totalFragments);

  memcpy(&header.fragmentSize, ptr, sizeof(header.fragmentSize));
  ptr += sizeof(header.fragmentSize);

  memcpy(&header.totalMessageSize, ptr, sizeof(header.totalMessageSize));
  ptr += sizeof(header.totalMessageSize);

  memcpy(&header.isLastFragment, ptr, sizeof(header.isLastFragment));
  ptr += sizeof(header.isLastFragment);

  memcpy(&header.checksum, ptr, sizeof(header.checksum));

  return header;
}

}  // namespace message_gateway