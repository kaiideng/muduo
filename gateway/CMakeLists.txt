cmake_minimum_required(VERSION 3.10)
project(IoTGateway)

# 设置C++标准
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED True)

# 查找muduo库
find_library(MUDUO_BASE_LIB muduo_base)
find_library(MUDUO_NET_LIB muduo_net)

# 查找Boost库
find_package(Boost REQUIRED COMPONENTS system thread)

# 包含头文件目录
include_directories(${Boost_INCLUDE_DIRS})
include_directories(${PROJECT_SOURCE_DIR})
include_directories(${PROJECT_SOURCE_DIR}/../muduo/base)
include_directories(${PROJECT_SOURCE_DIR}/../muduo/net)

# 源文件
set(SOURCE_FILES
    main.cc
    IoTGateway.cc
    TcpServer.cc
    UdpServer.cc
    ProtocolParser.cc
    DataRouter.cc
    ConfigParser.cc
)

# 查找JSON库
find_library(JSONCPP_LIB jsoncpp)
if (NOT JSONCPP_LIB)
    message(FATAL_ERROR "jsoncpp library not found")
endif()

# 可执行文件
add_executable(IoTGateway ${SOURCE_FILES})

# 链接库
target_link_libraries(IoTGateway
    ${MUDUO_BASE_LIB}
    ${MUDUO_NET_LIB}
    ${Boost_LIBRARIES}
    ${JSONCPP_LIB}
    pthread
)

# 安装目标
install(TARGETS IoTGateway DESTINATION bin)
