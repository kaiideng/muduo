// Copyright 2023, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#ifndef MUDUO_EXAMPLES_LOGCOLLECTOR_CRC32_H
#define MUDUO_EXAMPLES_LOGCOLLECTOR_CRC32_H

#include <cstdint>
#include <string>

// CRC32表
extern const uint32_t crc32_table[256];

// 计算字符串的CRC32值
uint32_t calculate_crc32(const std::string& data);

#endif // MUDUO_EXAMPLES_LOGCOLLECTOR_CRC32_H
