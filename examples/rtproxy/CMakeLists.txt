# CMakeLists.txt for RtProxyServer

cmake_minimum_required(VERSION 2.8.9)
project(rtproxy)

# 设置编译选项
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -std=c++11 -Wall -Wextra -pedantic")
set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -g -O0")
set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -O2 -DNDEBUG")

# 查找muduo库
find_package(muduo REQUIRED)

# 查找jsoncpp库
find_package(PkgConfig REQUIRED)
pkg_check_modules(JSONCPP REQUIRED jsoncpp)

# 包含头文件目录
include_directories(
  ${muduo_INCLUDE_DIRS}
  ${JSONCPP_INCLUDE_DIRS}
  ${PROJECT_SOURCE_DIR}
)

# 链接库目录
link_directories(
  ${muduo_LIBRARY_DIRS}
  ${JSONCPP_LIBRARY_DIRS}
)

# 源文件列表
set(SOURCES
  main.cc
  RtProxyServer.cc
  MessageCodec.cc
  ConnectionManager.cc
  StreamManager.cc
  MessageManager.cc
  Monitor.cc
)

# 生成可执行文件
add_executable(rtproxy ${SOURCES})

# 链接库
target_link_libraries(rtproxy
  ${muduo_LIBRARIES}
  ${JSONCPP_LIBRARIES}
  pthread
)

# 生成测试程序
add_executable(test_rtproxy test_rtproxy.cc
  RtProxyServer.cc
  MessageCodec.cc
  ConnectionManager.cc
  StreamManager.cc
  MessageManager.cc
  Monitor.cc
)

# 链接测试程序库
target_link_libraries(test_rtproxy
  ${muduo_LIBRARIES}
  ${JSONCPP_LIBRARIES}
  pthread
)

# 设置安装目录
install(TARGETS rtproxy test_rtproxy DESTINATION bin)
