# Copyright 2023, Your Name.  All rights reserved.
#
# Use of this source code is governed by a BSD-style license
# that can be found in the License file.

cmake_minimum_required(VERSION 3.10)
project(LogCollector)

# 设置C++标准
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 查找muduo库
find_library(MUDUO_BASE_LIB muduo_base)
find_library(MUDUO_NET_LIB muduo_net)

# 查找Boost库（如果需要）
# find_package(Boost REQUIRED COMPONENTS system)

# 包含muduo头文件目录
include_directories(${PROJECT_SOURCE_DIR}/../../)

# 日志采集器源文件
set(SOURCE_FILES
    LogCollector.cc
    main.cc
    crc32.cc
)

# 创建可执行文件
add_executable(logcollector ${SOURCE_FILES})

# 链接muduo库和其他依赖库
target_link_libraries(logcollector
    ${MUDUO_BASE_LIB}
    ${MUDUO_NET_LIB}
    pthread
    # ${Boost_LIBRARIES}
)

# 设置安装目标
install(TARGETS logcollector DESTINATION bin)
