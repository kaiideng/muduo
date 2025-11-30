#!/bin/bash

# IoT Gateway 构建脚本

# 颜色定义
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

# 检查是否安装了CMake
if ! command -v cmake &> /dev/null; then
    echo -e "${RED}错误：未找到CMake，请先安装CMake${NC}"
    exit 1
fi

# 检查是否安装了g++
if ! command -v g++ &> /dev/null; then
    echo -e "${RED}错误：未找到g++编译器，请先安装g++${NC}"
    exit 1
fi

# 检查muduo库是否存在
MUDUO_BASE_LIB=$(find /usr/local/lib -name "libmuduo_base.so")
MUDUO_NET_LIB=$(find /usr/local/lib -name "libmuduo_net.so")

if [ -z "$MUDUO_BASE_LIB" ] || [ -z "$MUDUO_NET_LIB" ]; then
    echo -e "${RED}错误：未找到muduo库，请先构建并安装muduo库${NC}"
    exit 1
fi

# 构建目录
BUILD_DIR="build"

# 清理构建目录
if [ -d "$BUILD_DIR" ]; then
    echo -e "${YELLOW}清理构建目录...${NC}"
    rm -rf "$BUILD_DIR"
fi

# 创建构建目录
mkdir -p "$BUILD_DIR"
cd "$BUILD_DIR"

# 运行CMake
 echo -e "${GREEN}运行CMake...${NC}"
cmake ..

if [ $? -ne 0 ]; then
    echo -e "${RED}错误：CMake配置失败${NC}"
    exit 1
fi

# 运行make
 echo -e "${GREEN}运行make...${NC}"
make -j$(nproc)

if [ $? -ne 0 ]; then
    echo -e "${RED}错误：make构建失败${NC}"
    exit 1
fi

# 构建测试程序
 echo -e "${GREEN}构建测试程序...${NC}"
cmake -DCMAKE_BUILD_TYPE=Debug -DCMAKE_MAKE_PROGRAM=make -G "Unix Makefiles" -S .. -B . -C CMakeLists.txt.test
make -j$(nproc)

if [ $? -ne 0 ]; then
    echo -e "${RED}错误：测试程序构建失败${NC}"
    exit 1
fi

# 构建性能测试程序
 echo -e "${GREEN}构建性能测试程序...${NC}"
cmake -DCMAKE_BUILD_TYPE=Release -DCMAKE_MAKE_PROGRAM=make -G "Unix Makefiles" -S .. -B . -C CMakeLists.txt.performance
make -j$(nproc)

if [ $? -ne 0 ]; then
    echo -e "${RED}错误：性能测试程序构建失败${NC}"
    exit 1
fi

# 安装
 echo -e "${GREEN}安装网关...${NC}"
sudo make install

if [ $? -ne 0 ]; then
    echo -e "${RED}错误：安装失败${NC}"
    exit 1
fi

# 完成
 echo -e "${GREEN}构建完成！${NC}"
 echo -e "${GREEN}网关可执行文件：/usr/local/bin/IoTGateway${NC}"
 echo -e "${GREEN}测试程序可执行文件：/usr/local/bin/TestIoTGateway${NC}"
 echo -e "${GREEN}性能测试程序可执行文件：/usr/local/bin/PerformanceTestIoTGateway${NC}"

cd ..

# 运行测试
read -p "是否运行测试程序？(y/n): " -n 1 -r
echo
if [[ $REPLY =~ ^[Yy]$ ]]; then
    echo -e "${GREEN}运行测试程序...${NC}"
    /usr/local/bin/TestIoTGateway
fi

# 运行性能测试
read -p "是否运行性能测试程序？(y/n): " -n 1 -r
echo
if [[ $REPLY =~ ^[Yy]$ ]]; then
    echo -e "${GREEN}运行性能测试程序...${NC}"
    /usr/local/bin/PerformanceTestIoTGateway
fi

# 提示用户如何启动网关
 echo -e "${GREEN}启动网关：sudo /usr/local/bin/IoTGateway [TCP端口] [UDP端口]${NC}"
 echo -e "${GREEN}默认TCP端口：8888${NC}"
 echo -e "${GREEN}默认UDP端口：8889${NC}"
