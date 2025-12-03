# Copyright 2024, Your Name. All rights reserved.
#
# Use of this source code is governed by a BSD-style license
# that can be found in the License file.

cmake_minimum_required(VERSION 3.10)
project(MessageGateway)

# 设置C++标准
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 编译选项
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra -O2 -pthread")

# 查找muduo库
find_package(muduo REQUIRED)

# 包含目录
include_directories(
    ${muduo_INCLUDE_DIRS}
    ${PROJECT_SOURCE_DIR}
)

# 源文件
set(GATEWAY_SOURCES
    MessageGateway.cc
)

# 生成静态库
add_library(message_gateway STATIC ${GATEWAY_SOURCES})

# 链接muduo库
target_link_libraries(message_gateway
    ${muduo_LIBRARIES}
)

# 生成服务器可执行文件
add_executable(gateway_server gateway_server.cc)
target_link_libraries(gateway_server
    message_gateway
    ${muduo_LIBRARIES}
)

# 生成客户端可执行文件
add_executable(gateway_client gateway_client.cc)
target_link_libraries(gateway_client
    ${muduo_LIBRARIES}
)

# 安装目标
install(TARGETS message_gateway gateway_server gateway_client
    ARCHIVE DESTINATION lib
    RUNTIME DESTINATION bin
)

install(FILES MessageGateway.h
    DESTINATION include
)