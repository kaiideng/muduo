cmake_minimum_required(VERSION 3.0)
project(LogCollectorServer)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Find muduo library
find_library(MUDUO_BASE_LIB muduo_base)
find_library(MUDUO_NET_LIB muduo_net)

# Include directories
include_directories(${PROJECT_SOURCE_DIR}/../../)

# Source files
set(SOURCES
    main.cc
    LogCollectorServer.cc
)

# Header files
set(HEADERS
    LogCollectorServer.h
)

# Executable
add_executable(logcollector ${SOURCES} ${HEADERS})
add_executable(logclient test_client.cc)

# Link libraries
target_link_libraries(logcollector
    ${MUDUO_BASE_LIB}
    ${MUDUO_NET_LIB}
    pthread
)

target_link_libraries(logclient
    ${MUDUO_BASE_LIB}
    ${MUDUO_NET_LIB}
    pthread
)
