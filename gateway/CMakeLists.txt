# CMakeLists.txt for distributed message gateway

cmake_minimum_required(VERSION 3.10)
project(distributed_message_gateway)

# 设置C++标准
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 编译选项
if(MSVC)
    add_compile_options(/W4 /WX)
else()
    add_compile_options(-Wall -Wextra -Werror -pedantic)
endif()

# 查找muduo库
find_package(muduo REQUIRED)

# 查找nlohmann_json库
find_package(nlohmann_json REQUIRED)

# 源文件
set(SOURCES
    main.cc
    Gateway.cc
    Message.cc
    UserGroup.cc
    ClusterManager.cc
    MessageFragmenter.cc
    MessageReassembler.cc
    Monitor.cc
    WebMonitorServer.cc
)

# 头文件
set(HEADERS
    Gateway.h
    Message.h
    UserGroup.h
    ClusterManager.h
    MessageFragmenter.h
    MessageReassembler.h
    Monitor.h
    WebMonitorServer.h
)

# 创建可执行文件
add_executable(gateway ${SOURCES} ${HEADERS})

# 链接库
target_link_libraries(gateway
    muduo_net
    muduo_base
    nlohmann_json::nlohmann_json
    pthread
)

# 包含目录
target_include_directories(gateway
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${muduo_INCLUDE_DIRS}
        ${nlohmann_json_INCLUDE_DIRS}
)

# 安装配置
install(TARGETS gateway
    RUNTIME DESTINATION bin
    LIBRARY DESTINATION lib
    ARCHIVE DESTINATION lib
)

# 安装Web静态文件
install(DIRECTORY web/
    DESTINATION share/gateway/web
    FILES_MATCHING PATTERN "*.html" PATTERN "*.css" PATTERN "*.js"
)

# 打印配置信息
message(STATUS "CMake configuration completed successfully!")
message(STATUS "Project: ${PROJECT_NAME}")
message(STATUS "C++ Standard: ${CMAKE_CXX_STANDARD}")
message(STATUS "Muduo Include Dir: ${muduo_INCLUDE_DIRS}")
message(STATUS "nlohmann_json Include Dir: ${nlohmann_json_INCLUDE_DIRS}")
