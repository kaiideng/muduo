# IoT Gateway

基于muduo网络库开发的高并发物联网设备通信网关，支持TCP长连接和UDP无连接的设备数据上报，解析不同厂商的自定义协议格式后，按设备ID将数据路由至对应业务模块。

## 功能特性

- **高并发支持**：基于muduo网络库，支持10万+并发设备接入
- **多协议支持**：同时处理TCP长连接和UDP无连接的设备数据
- **协议解析**：支持不同厂商的自定义协议格式解析
- **数据路由**：按设备ID将数据路由至对应业务模块
- **低延迟**：单条指令的端到端处理延迟不超过10ms
- **异步日志**：使用异步日志系统，减少性能开销

## 项目结构

```
gateway/
├── main.cc                    # 网关主函数
├── IoTGateway.h               # 网关主类头文件
├── IoTGateway.cc              # 网关主类实现文件
├── TcpServer.h                # TCP服务器头文件
├── TcpServer.cc               # TCP服务器实现文件
├── UdpServer.h                # UDP服务器头文件
├── UdpServer.cc               # UDP服务器实现文件
├── ProtocolParser.h           # 协议解析模块头文件
├── ProtocolParser.cc          # 协议解析模块实现文件
├── DataRouter.h               # 数据路由模块头文件
├── DataRouter.cc              # 数据路由模块实现文件
├── CMakeLists.txt             # CMake构建文件
└── README.md                   # 项目说明文档
```

## 协议格式

### VendorA 协议格式
- 协议头：VA (2字节)
- 设备ID：8字节
- 数据类型：2字节
- 负载长度：4字节 (网络字节序)
- 负载：可变长度

### VendorB 协议格式
- 协议头：VB (2字节)
- 数据类型：1字节
- 设备ID：10字节
- 负载：可变长度

### VendorC 协议格式
- 协议头：VC (2字节)
- 设备ID：6字节
- 数据类型：3字节
- 负载长度：2字节 (网络字节序)
- 负载：可变长度

## 构建方法

1. 确保已经安装了CMake和g++编译器
2. 克隆muduo网络库到本地
3. 构建muduo网络库
4. 进入gateway目录
5. 创建build目录并进入
6. 运行cmake ..
7. 运行make

```bash
cd gateway
mkdir build
cd build
cmake ..
make
```

## 使用方法

### 启动网关

```bash
./IoTGateway [TCP端口] [UDP端口]
```

默认TCP端口为8888，UDP端口为8889。

### 注册数据路由

在业务模块中，通过DataRouter的registerRoute方法注册设备数据的处理函数：

```cpp
#include "DataRouter.h"

void handleDeviceData(const DeviceData& deviceData) {
    // 处理设备数据的业务逻辑
}

int main() {
    // 获取DataRouter实例
    DataRouter* router = gateway.getDataRouter();
    
    // 注册设备数据处理函数
    router->registerRoute("device123", handleDeviceData);
    
    // ...
}
```

## 性能优化

- **线程池优化**：根据CPU核心数调整线程池大小
- **内存池优化**：使用内存池减少内存分配开销
- **协议解析优化**：使用高效的协议解析算法
- **日志优化**：使用异步日志减少性能开销
- **网络优化**：调整TCP参数，如缓冲区大小、超时时间等

## 故障排查

- **查看日志**：网关日志文件位于当前目录下的IoTGateway.log
- **网络检查**：使用telnet或nc命令检查TCP端口是否开放
- **协议检查**：使用Wireshark等工具捕获网络数据包，检查协议格式是否正确
- **性能检查**：使用top、vmstat等工具检查系统性能指标

## 许可证

MIT License
