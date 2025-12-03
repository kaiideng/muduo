# Copyright 2024, Trae AI.  All rights reserved.
#
# Use of this source code is governed by a BSD-style license
# that can be found in the License file.

# Author: Trae AI (traeai@traeai.com)

cmake_minimum_required(VERSION 3.10)
project(RealtimeProxy)

# 设置C++标准
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 查找muduo库
find_library(MUDUO_BASE_LIB muduo_base)
find_library(MUDUO_NET_LIB muduo_net)

# 查找Boost库（如果需要）
# find_package(Boost REQUIRED COMPONENTS ...)

# 设置包含目录
include_directories(../../)

# 添加源文件
set(SOURCES
  main.cc
  RealtimeProxy.cc
  MessageProtocol.cc
)

# 添加头文件
set(HEADERS
  RealtimeProxy.h
  MessageProtocol.h
)

# 创建可执行文件
add_executable(realtime_proxy ${SOURCES} ${HEADERS})

# 链接库
target_link_libraries(realtime_proxy
  ${MUDUO_NET_LIB}
  ${MUDUO_BASE_LIB}
  pthread
)

# 性能测试工具
add_executable(performance_test performance_test.cc MessageProtocol.cc)
target_link_libraries(performance_test
  ${MUDUO_NET_LIB}
  ${MUDUO_BASE_LIB}
  pthread
)

# 设置安装目录
install(TARGETS realtime_proxy performance_test DESTINATION bin)
