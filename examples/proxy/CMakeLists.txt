# Copyright 2010, Shuo Chen.  All rights reserved.
# http://code.google.com/p/muduo/
#
# Use of this source code is governed by a BSD-style license
# that can be found in the License file.

project(proxy)

cmake_minimum_required(VERSION 2.8)

set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -std=c++11 -O2 -Wall -Wextra -Werror")

include_directories(${PROJECT_SOURCE_DIR}/../../)

link_directories(${PROJECT_SOURCE_DIR}/../../build/release/lib)

add_executable(proxy proxy.cc MessageProxy.cc)

# 链接muduo库
target_link_libraries(proxy muduo_net muduo_base pthread)

# 安装目标
install(TARGETS proxy DESTINATION bin)
