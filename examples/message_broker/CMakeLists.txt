cmake_minimum_required(VERSION 3.0)
project(MessageBroker)

# 设置C++标准
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 查找muduo库
find_package(muduo REQUIRED)

# 包含muduo头文件
include_directories(${MUDUO_INCLUDE_DIRS})

# 链接muduo库
link_directories(${MUDUO_LIBRARY_DIRS})

# 编译消息代理
add_executable(broker broker_main.cc MessageBroker.cc)
target_link_libraries(broker ${MUDUO_LIBRARIES} pthread)

# 编译客户端示例
add_executable(client client_main.cc)
target_link_libraries(client ${MUDUO_LIBRARIES} pthread)
