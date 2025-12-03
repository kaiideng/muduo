# CMakeLists.txt for Vehicle Message Broker

cmake_minimum_required(VERSION 3.5)
project(VehicleMessageBroker)

# 设置编译选项
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra -O2")

# 查找muduo库
find_library(MUDUO_BASE muduo_base HINTS "${CMAKE_SOURCE_DIR}/../build/lib")
find_library(MUDUO_NET muduo_net HINTS "${CMAKE_SOURCE_DIR}/../build/lib")

if(NOT MUDUO_BASE OR NOT MUDUO_NET)
    message(FATAL_ERROR "muduo libraries not found. Please build muduo first.")
endif()

# 查找Boost库（muduo依赖Boost）
find_package(Boost REQUIRED)

# 设置包含目录
include_directories(
    ${CMAKE_SOURCE_DIR}/../
    ${Boost_INCLUDE_DIRS}
)

# 设置链接目录
link_directories(
    ${CMAKE_SOURCE_DIR}/../build/lib
)

# 添加可执行文件
add_executable(vehicle_message_broker
    main.cc
    VehicleMessageBroker.cc
    MessagePriorityScheduler.cc
    SmartRouter.cc
    MessageCompressor.cc
    MessageResender.cc
    WebApiServer.cc
)

# 添加测试客户端可执行文件
add_executable(test_client
    test_client.cc
)

# 链接库
target_link_libraries(vehicle_message_broker
    ${MUDUO_NET}
    ${MUDUO_BASE}
    ${Boost_LIBRARIES}
    pthread
)

# 链接测试客户端库
target_link_libraries(test_client
    ${MUDUO_NET}
    ${MUDUO_BASE}
    ${Boost_LIBRARIES}
    pthread
)

# 安装目标
install(TARGETS vehicle_message_broker test_client
    RUNTIME DESTINATION bin
)
