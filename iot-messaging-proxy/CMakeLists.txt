# CMake 最低版本要求
cmake_minimum_required(VERSION 3.10)

# 项目名称
project(iot-messaging-proxy VERSION 1.0.0 LANGUAGES CXX)

# C++ 标准设置
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 编译选项
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra -Wpedantic -O2")
    set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -g -O0")
elseif(MSVC)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} /W4 /O2")
    set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} /Zi /Od")
endif()

# 查找 Muduo 库
find_package(muduo REQUIRED)

# 查找 zlib 库
find_package(ZLIB REQUIRED)

# 包含目录
include_directories(
    ${PROJECT_SOURCE_DIR}/include
    ${muduo_INCLUDE_DIRS}
    ${ZLIB_INCLUDE_DIRS}
)

# 源文件
set(SOURCES
    src/server/IoTMessageProxy.cc
    src/router/GeoRouter.cc
    src/monitoring/MonitorServer.cc
    src/main.cc
)

# 头文件
set(HEADERS
    include/iot-proxy/IoTMessageProxy.h
    include/iot-proxy/GeoRouter.h
    include/iot-proxy/MonitorServer.h
)

# 生成可执行文件
add_executable(${PROJECT_NAME} ${SOURCES} ${HEADERS})

# 链接库
target_link_libraries(${PROJECT_NAME}
    muduo_net
    muduo_base
    ${ZLIB_LIBRARIES}
    pthread
)

# 安装目标
install(TARGETS ${PROJECT_NAME}
    RUNTIME DESTINATION bin
)

# 安装头文件
install(FILES include/iot-proxy/IoTMessageProxy.h include/iot-proxy/GeoRouter.h include/iot-proxy/MonitorServer.h DESTINATION include/iot-proxy)

# 安装 Web 静态文件
install(DIRECTORY web/public/
    DESTINATION share/${PROJECT_NAME}/web
    FILES_MATCHING PATTERN "*.html"
    FILES_MATCHING PATTERN "*.css"
    FILES_MATCHING PATTERN "*.js"
)

# 测试相关
option(BUILD_TESTS "Build test cases" OFF)
if(BUILD_TESTS)
    enable_testing()

    # 性能测试用例
    add_executable(performance_test tests/performance_test.cc)
    set_target_properties(performance_test PROPERTIES
        CXX_STANDARD 11
        CXX_STANDARD_REQUIRED ON
    )

    # 链接库
    target_link_libraries(performance_test
        muduo_net
        muduo_base
        pthread
        ${ZLIB_LIBRARIES}
    )

    # 包含目录
    target_include_directories(performance_test PRIVATE
        ${PROJECT_SOURCE_DIR}/include
        ${muduo_INCLUDE_DIRS}
    )

    add_test(NAME performance_test COMMAND performance_test 127.0.0.1 9000 all)
    add_subdirectory(tests)
endif()

# 打印配置信息
message(STATUS "项目名称: ${PROJECT_NAME}")
message(STATUS "版本: ${PROJECT_VERSION}")
message(STATUS "C++ 标准: ${CMAKE_CXX_STANDARD}")
message(STATUS "Muduo 包含目录: ${muduo_INCLUDE_DIRS}")
message(STATUS "zlib 包含目录: ${ZLIB_INCLUDE_DIRS}")
message(STATUS "生成可执行文件: ${PROJECT_NAME}")
