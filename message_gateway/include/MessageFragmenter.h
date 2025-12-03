// Copyright 2024, Message Gateway Team. All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#ifndef MESSAGE_FRAGMENTER_H
#define MESSAGE_FRAGMENTER_H

#include "MessageGatewayServer.h"
#include <unordered_map>
#include <string>
#include <mutex>
#include <vector>

namespace message_gateway {

/// 消息分片头部结构体
struct MessageFragmentHeader {
  uint64_t messageId;  ///< 消息ID
  uint32_t fragmentId;  ///< 分片ID
  uint32_t totalFragments;  ///< 总分片数
  uint32_t fragmentSize;  ///< 分片大小
  uint64_t totalMessageSize;  ///< 总消息大小
  uint8_t isLastFragment;  ///< 是否为最后一个分片
  uint32_t checksum;  ///< 分片校验和
};

/// 消息重组上下文
struct MessageReassemblyContext {
  uint64_t messageId;  ///< 消息ID
  uint64_t totalMessageSize;  ///< 总消息大小
  uint32_t totalFragments;  ///< 总分片数
  std::vector<std::string> fragments;  ///< 已接收的分片
  std::vector<bool> receivedFlags;  ///< 已接收的分片标志
  uint32_t receivedCount;  ///< 已接收的分片数
  muduo::Timestamp lastActivityTime;  ///< 最后活动时间
};

///
/// 消息分片器
/// 实现消息分片传输和断点续传功能
///
class MessageFragmenter : noncopyable {
public:
  explicit MessageFragmenter(MessageGatewayServer* server);
  ~MessageFragmenter();

  /// 分片消息
  /// @param message 原始消息
  /// @param fragmentSize 分片大小
  /// @return 分片后的消息列表
  std::vector<std::string> fragmentMessage(const std::string& message, uint32_t fragmentSize = 1024 * 1024);

  /// 重组消息
  /// @param fragment 分片消息
  /// @param conn 连接对象
  /// @return 重组后的完整消息，如果尚未重组完成则返回空字符串
  std::string reassembleMessage(const std::string& fragment, const muduo::net::TcpConnectionPtr& conn);

  /// 获取消息重组状态
  /// @param messageId 消息ID
  /// @param conn 连接对象
  /// @return 重组状态，如果消息不存在则返回空字符串
  std::string getReassemblyStatus(uint64_t messageId, const muduo::net::TcpConnectionPtr& conn);

  /// 清理超时的重组上下文
  /// @param timeout 超时时间（秒）
  void cleanTimeoutContexts(int timeout = 60);

private:
  MessageGatewayServer* server_;  ///< 所属的服务器实例

  std::mutex mutex_;  ///< 保护数据结构的互斥锁

  /// 连接ID到消息重组上下文的映射
  std::unordered_map<std::string, std::unordered_map<uint64_t, MessageReassemblyContext>> connIdToReassemblyContexts_;

  /// 生成消息ID
  uint64_t generateMessageId();

  /// 计算校验和
  uint32_t calculateChecksum(const std::string& data);

  /// 序列化分片头部
  std::string serializeFragmentHeader(const MessageFragmentHeader& header);

  /// 反序列化分片头部
  MessageFragmentHeader deserializeFragmentHeader(const std::string& data);
};

}  // namespace message_gateway

#endif  // MESSAGE_FRAGMENTER_H