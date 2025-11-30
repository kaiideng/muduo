cmake_minimum_required(VERSION 3.10)
project(service_registry)

# Set C++ standard
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED True)

# Find muduo library
find_library(MUDUO_BASE_LIB muduo_base)
find_library(MUDUO_NET_LIB muduo_net)

# Include directories
include_directories(${CMAKE_CURRENT_SOURCE_DIR})
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/../)

# Source files
set(SOURCES
    ServiceNode.cc
    HeartbeatDetector.cc
    ServiceRegistry.cc
)

# Header files
set(HEADERS
    ServiceNode.h
    HeartbeatDetector.h
    ServiceRegistry.h
)

# Create library
add_library(service_registry STATIC ${SOURCES} ${HEADERS})

# Link muduo libraries
target_link_libraries(service_registry ${MUDUO_BASE_LIB} ${MUDUO_NET_LIB} pthread)

# Create example executable
add_executable(service_registry_example example.cc)

# Link example to service_registry and muduo libraries
target_link_libraries(service_registry_example service_registry ${MUDUO_BASE_LIB} ${MUDUO_NET_LIB} pthread)
