// Copyright (c) 2024 Vehicle Message Broker Project
// Use of this source code is governed by a BSD-style license

#include "MessageCompressor.h"
#include "muduo/base/Logging.h"
#include "muduo/net/ZlibStream.h"
#include <zlib.h>

using namespace muduo;
using namespace muduo::net;

MessageCompressor::MessageCompressor()
  : compressionLevel_(Z_DEFAULT_COMPRESSION)  // 默认压缩级别
{
  LOG_INFO << "MessageCompressor::MessageCompressor";
}

MessageCompressor::~MessageCompressor()
{
  LOG_INFO << "MessageCompressor::~MessageCompressor";
}

bool MessageCompressor::compress(const std::string& input, std::string& output) const
{
  if (input.empty())
  {
    output.clear();
    return true;
  }
  
  try
  {
    ZlibOutputStream compressor(&output, compressionLevel_);
    compressor.write(input.data(), input.size());
    compressor.finish();
    
    LOG_DEBUG << "Compressed message: " << input.size() << " bytes -> " << output.size() << " bytes";
    
    return true;
  }
  catch (const std::exception& e)
  {
    LOG_ERROR << "Failed to compress message: " << e.what();
    return false;
  }
}

bool MessageCompressor::decompress(const std::string& input, std::string& output) const
{
  if (input.empty())
  {
    output.clear();
    return true;
  }
  
  try
  {
    ZlibInputStream decompressor(input.data(), input.size());
    char buffer[1024];
    int n;
    
    output.clear();
    while ((n = decompressor.read(buffer, sizeof(buffer))) > 0)
    {
      output.append(buffer, n);
    }
    
    LOG_DEBUG << "Decompressed message: " << input.size() << " bytes -> " << output.size() << " bytes";
    
    return true;
  }
  catch (const std::exception& e)
  {
    LOG_ERROR << "Failed to decompress message: " << e.what();
    return false;
  }
}

double MessageCompressor::getCompressionRatio(const std::string& input, const std::string& output) const
{
  if (input.empty())
  {
    return 1.0;
  }
  
  return static_cast<double>(output.size()) / static_cast<double>(input.size());
}

bool MessageCompressor::isCompressionSupported()
{
  // 检查zlib库是否可用
  z_stream stream;
  stream.zalloc = Z_NULL;
  stream.zfree = Z_NULL;
  stream.opaque = Z_NULL;
  
  int result = deflateInit(&stream, Z_DEFAULT_COMPRESSION);
  if (result == Z_OK)
  {
    deflateEnd(&stream);
    return true;
  }
  
  return false;
}
