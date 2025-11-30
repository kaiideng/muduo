#!/bin/bash

# 消息转发代理构建脚本

# 颜色定义
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

# 检查是否安装了CMake
if ! command -v cmake &> /dev/null; then
    echo -e "${RED}CMake is not installed. Please install CMake first.${NC}"
    exit 1
fi

# 检查是否安装了g++
if ! command -v g++ &> /dev/null; then
    echo -e "${RED}g++ is not installed. Please install g++ first.${NC}"
    exit 1
fi

# 创建构建目录
BUILD_DIR="build"
if [ -d "$BUILD_DIR" ]; then
    echo -e "${YELLOW}Build directory already exists. Cleaning it...${NC}"
    rm -rf "$BUILD_DIR"/*
else
    echo -e "${GREEN}Creating build directory...${NC}"
    mkdir -p "$BUILD_DIR"
fi

# 进入构建目录
cd "$BUILD_DIR"

# 运行CMake生成构建文件
echo -e "${GREEN}Running CMake...${NC}"
cmake ..
if [ $? -ne 0 ]; then
    echo -e "${RED}CMake configuration failed.${NC}"
    exit 1
fi

# 编译项目
echo -e "${GREEN}Compiling project...${NC}"
make -j$(nproc)
if [ $? -ne 0 ]; then
    echo -e "${RED}Compilation failed.${NC}"
    exit 1
fi

echo -e "${GREEN}Build completed successfully!${NC}"
echo -e "${GREEN}Proxy server executable: message_proxy${NC}"
echo -e "${GREEN}Client example executable: client_example${NC}"
