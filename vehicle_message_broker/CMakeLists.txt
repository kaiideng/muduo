cmake_minimum_required(VERSION 3.10)
project(VehicleMessageBroker)

# 设置C++标准
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 查找muduo库
find_package(muduo REQUIRED)

# 查找依赖库
find_package(Boost REQUIRED COMPONENTS system filesystem)
find_package(ZLIB REQUIRED)
find_package(Protobuf REQUIRED)
find_package(Threads REQUIRED)
find_package(jsoncpp REQUIRED)

# 包含头文件目录
include_directories(
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${muduo_INCLUDE_DIRS}
    ${Boost_INCLUDE_DIRS}
    ${ZLIB_INCLUDE_DIRS}
    ${PROTOBUF_INCLUDE_DIRS}
    ${JSONCPP_INCLUDE_DIRS}
)

# 源文件
set(SOURCES
    src/VehicleMessageBroker.cc
    src/main.cc
)

# 生成可执行文件
add_executable(vehicle_message_broker ${SOURCES})

# 链接库
target_link_libraries(vehicle_message_broker
    muduo_net
    muduo_base
    ${Boost_LIBRARIES}
    ${ZLIB_LIBRARIES}
    ${PROTOBUF_LIBRARIES}
    ${JSONCPP_LIBRARIES}
    ${CMAKE_THREAD_LIBS_INIT}
    ws2_32
    wsock32
)

# 设置编译选项
if(MSVC)
    target_compile_options(vehicle_message_broker PRIVATE /W4 /WX)
else()
    target_compile_options(vehicle_message_broker PRIVATE -Wall -Wextra -Werror)
endif()

# 安装目标
install(TARGETS vehicle_message_broker
    RUNTIME DESTINATION bin
    LIBRARY DESTINATION lib
    ARCHIVE DESTINATION lib
)

# 安装头文件
install(DIRECTORY include/
    DESTINATION include
)

# 安装Web前端文件
install(DIRECTORY web/
    DESTINATION share/vehicle_message_broker/web
)
