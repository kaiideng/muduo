cmake_minimum_required(VERSION 2.8)
project(iotgateway)

set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -std=c++11 -O2 -Wall -Wextra")

include_directories(../../)

link_directories(../../build/lib)

add_executable(iotgateway iotgateway.cc)

 target_link_libraries(iotgateway muduo_net muduo_base pthread)
