#!/bin/bash

# 构建脚本 for RtProxyServer

# 设置颜色
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

# 检查是否安装了CMake
if ! command -v cmake &> /dev/null; then
    echo -e "${RED}CMake is not installed. Please install CMake first.${NC}"
    exit 1
fi

# 检查是否安装了pkg-config
if ! command -v pkg-config &> /dev/null; then
    echo -e "${RED}pkg-config is not installed. Please install pkg-config first.${NC}"
    exit 1
fi

# 检查是否安装了jsoncpp
if ! pkg-config --exists jsoncpp; then
    echo -e "${RED}jsoncpp is not installed. Please install jsoncpp first.${NC}"
    exit 1
fi

# 检查是否安装了muduo
if ! pkg-config --exists muduo; then
    echo -e "${RED}muduo is not installed. Please install muduo first.${NC}"
    exit 1
fi

# 创建构建目录
BUILD_DIR="build"
if [ ! -d "$BUILD_DIR" ]; then
    mkdir -p "$BUILD_DIR"
    echo -e "${GREEN}Created build directory: $BUILD_DIR${NC}"
fi

# 进入构建目录
cd "$BUILD_DIR"

# 生成Makefile
echo -e "${YELLOW}Generating Makefile...${NC}"
cmake ..
if [ $? -ne 0 ]; then
    echo -e "${RED}Failed to generate Makefile.${NC}"
    exit 1
fi

# 编译
echo -e "${YELLOW}Compiling...${NC}"
make -j$(nproc)
if [ $? -ne 0 ]; then
    echo -e "${RED}Failed to compile.${NC}"
    exit 1
fi

# 安装
echo -e "${YELLOW}Installing...${NC}"
sudo make install
if [ $? -ne 0 ]; then
    echo -e "${RED}Failed to install.${NC}"
    exit 1
fi

echo -e "${GREEN}Build and install completed successfully.${NC}"
echo -e "${GREEN}You can now run: rtproxy${NC}"
echo -e "${GREEN}Or run tests: test_rtproxy${NC}"
