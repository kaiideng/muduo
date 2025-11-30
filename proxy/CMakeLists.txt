cmake_minimum_required(VERSION 3.10)
project(MessageProxy)

# 设置C++标准
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 查找muduo库
find_library(MUDUO_BASE muduo_base)
find_library(MUDUO_NET muduo_net)

# 查找Boost库（muduo可能依赖Boost）
find_package(Boost REQUIRED COMPONENTS system)

# 包含头文件目录
include_directories(
    ${PROJECT_SOURCE_DIR}
    ${Boost_INCLUDE_DIRS}
)

# 代理服务器可执行文件
add_executable(message_proxy
    main.cc
    MessageProxy.cc
)

# 链接库
target_link_libraries(message_proxy
    ${MUDUO_BASE}
    ${MUDUO_NET}
    ${Boost_LIBRARIES}
    pthread
)

# 客户端示例可执行文件
add_executable(client_example
    client_main.cc
    ClientExample.cc
)

# 链接库
target_link_libraries(client_example
    ${MUDUO_BASE}
    ${MUDUO_NET}
    ${Boost_LIBRARIES}
    pthread
)
