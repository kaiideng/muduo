#!/bin/bash

# 编译实时通信代理和性能测试工具

# 创建构建目录
mkdir -p build
cd build

# 运行CMake
cmake ..

# 编译
make -j4

# 安装
make install

# 清理
cd ..
rm -rf build

echo "编译完成！"
echo "可执行文件已安装到 /usr/local/bin/ 目录下："
echo "- realtime_proxy: 实时通信代理服务器"
echo "- performance_test: 性能测试工具"
