# CMakeLists.txt for MediaProxy example

cmake_minimum_required(VERSION 3.10)
project(MediaProxy)

# Set C++ standard
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Find muduo library
find_package(muduo REQUIRED)

# Include directories
include_directories(
    ${muduo_INCLUDE_DIRS}
    ${CMAKE_CURRENT_SOURCE_DIR}
)

# Source files
set(MEDIA_PROXY_SOURCES
    MediaProxy.cc
    MediaProxyMain.cc
    MonitorServer.cc
)

# Executable
add_executable(mediaproxy ${MEDIA_PROXY_SOURCES})

# Link libraries
target_link_libraries(mediaproxy
    ${muduo_LIBRARIES}
    pthread
)

# 设置编译选项
if(CMAKE_COMPILER_IS_GNUCXX)
    target_compile_options(mediaproxy PRIVATE -Wall -Wextra -O2)
endif()

# 测试客户端
add_executable(testclient TestClient.cc)

target_link_libraries(testclient
    ${muduo_LIBRARIES}
    pthread
)

if(CMAKE_COMPILER_IS_GNUCXX)
    target_compile_options(testclient PRIVATE -Wall -Wextra -O2)
endif()

# Install target
install(TARGETS mediaproxy
    RUNTIME DESTINATION bin
)
