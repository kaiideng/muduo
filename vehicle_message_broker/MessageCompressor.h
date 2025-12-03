// Copyright (c) 2024 Vehicle Message Broker Project
// Use of this source code is governed by a BSD-style license

#ifndef MESSAGE_COMPRESSOR_H
#define MESSAGE_COMPRESSOR_H

#include "muduo/base/Types.h"
#include <string>

namespace muduo
{
namespace net
{

class MessageCompressor : noncopyable
{
public:
  MessageCompressor();
  ~MessageCompressor();
  
  // 压缩消息
  // 输入: 原始消息
  // 输出: 压缩后的消息
  // 返回值: 压缩是否成功
  bool compress(const std::string& input, std::string& output) const;
  
  // 解压缩消息
  // 输入: 压缩后的消息
  // 输出: 原始消息
  // 返回值: 解压缩是否成功
  bool decompress(const std::string& input, std::string& output) const;
  
  // 获取压缩率（压缩后的大小 / 原始大小）
  double getCompressionRatio(const std::string& input, const std::string& output) const;
  
  // 检查是否支持压缩
  static bool isCompressionSupported();
  
private:
  // 压缩级别（0-9，0表示不压缩，9表示最高压缩比）
  int compressionLevel_;
};

}  // namespace net
}  // namespace muduo

#endif  // MESSAGE_COMPRESSOR_H
