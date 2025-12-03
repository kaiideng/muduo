# CMakeLists.txt for Message Gateway Server
cmake_minimum_required(VERSION 3.10)
project(MessageGatewayServer)

# 设置编译选项
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED True)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra -pedantic")

# 查找muduo库
find_library(MUDUO_BASE_LIB muduo_base PATHS ../muduo/base)
find_library(MUDUO_NET_LIB muduo_net PATHS ../muduo/net)

# 包含头文件目录
include_directories(
    ${PROJECT_SOURCE_DIR}/include
    ${PROJECT_SOURCE_DIR}/../muduo
)

# 源文件
set(SOURCES
    src/MessageGatewayServer.cc
    src/UserGroup.cc
    src/MessageFragmenter.cc
    src/MessageRouter.cc
    src/main.cc
)

# 生成可执行文件
add_executable(MessageGatewayServer ${SOURCES})

# 链接库
target_link_libraries(MessageGatewayServer
    ${MUDUO_BASE_LIB}
    ${MUDUO_NET_LIB}
    pthread
)

# 安装目标
install(TARGETS MessageGatewayServer DESTINATION bin)

# 测试
enable_testing()
add_subdirectory(tests)