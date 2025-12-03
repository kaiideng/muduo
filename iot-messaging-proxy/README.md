# 车联网消息代理系统

基于 Muduo C++ 网络库开发的高性能车联网消息代理系统，支持大规模车载终端连接、优先级消息调度、地理位置智能路由等功能。

## 功能特性

### 核心功能
- **高并发连接**: 支持 15 万+ 车载终端的 TCP 长连接
- **优先级消息调度**: 紧急消息（≤50ms）、高优先级消息、普通消息（≤200ms）分级处理
- **地理位置智能路由**: 基于车辆位置的消息转发和区域广播
- **弱网优化**: 消息压缩传输（zlib）和断连后就近节点补发
- **实时监控**: Web 可视化终端在线状态、消息调度占比及压缩效率

### 技术特性
- 基于 Muduo 网络库，高性能 Reactor 模式
- 多线程架构，支持自定义 IO 线程数
- 线程安全的消息队列和连接管理
- 支持跨平台编译（Linux/Windows）

## 系统架构

```
┌─────────────────┐    ┌─────────────────┐    ┌─────────────────┐
│   车载终端     │    │   路侧设备     │    │   云端服务器     │
│  (Vehicle)     │    │  (Roadside)    │    │  (Cloud)        │
└─────────────────┘    └─────────────────┘    └─────────────────┘
         │                     │                     │
         ▼                     ▼                     ▼
┌─────────────────────────────────────────────────────────┐
│                消息代理服务器 (Message Proxy)             │
│  ┌──────────────┐ ┌──────────────┐ ┌──────────────┐    │
│  │ 连接管理模块  │ │ 消息调度模块  │ │ 路由管理模块  │    │
│  │ Connection   │ │ Scheduler    │ │ Router       │    │
│  └──────────────┘ └──────────────┘ └──────────────┘    │
│  ┌──────────────┐ ┌──────────────┐ ┌──────────────┐    │
│  │ 压缩模块    │ │ 持久化模块    │ │ 监控模块      │    │
│  │ Compression │ │ Persistence  │ │ Monitor      │    │
│  └──────────────┘ └──────────────┘ └──────────────┘    │
└─────────────────────────────────────────────────────────┘
         │
         ▼
┌─────────────────┐
│   Web 监控界面  │
│  Monitor UI     │
└─────────────────┘
```

## 消息格式

系统使用二进制消息格式，结构如下：

```
┌─────────┬─────────┬─────────┬─────────┬─────────┬─────────┐
│ 版本号  │ 优先级  │ 终端类型│ 源终端ID│ 目标终端│ 消息长度│
│ (1字节) │ (1字节) │ (1字节) │(16字节) │(16字节) │ (4字节)│
├─────────┼─────────┼─────────┼─────────┼─────────┼─────────┤
│                     消息体 (变长)                      │
└───────────────────────────────────────────────────────┘
```

### 消息优先级
- **0x01**: EMERGENCY (紧急消息，延迟 ≤50ms)
- **0x02**: HIGH (高优先级消息)
- **0x03**: MEDIUM (普通消息，延迟 ≤200ms)
- **0x04**: LOW (低优先级消息)

### 终端类型
- **0x01**: VEHICLE (车载终端)
- **0x02**: ROADSIDE (路侧设备)
- **0x03**: CLOUD (云端服务器)

## 编译安装

### 环境要求
- CMake 3.10 或更高版本
- C++17 编译器 (GCC 7+, Clang 6+, MSVC 2019+)
- Muduo 网络库
- zlib 压缩库

### 编译步骤

1. 创建构建目录：
```bash
mkdir build
cd build
```

2. 生成构建文件：
```bash
cmake ..
```

3. 编译项目：
```bash
make -j4
```

4. 安装（可选）：
```bash
make install
```

## 运行系统

### 基本用法

```bash
./iot-messaging-proxy [options]
```

### 命令行选项

| 选项 | 描述 | 默认值 |
|------|------|--------|
| -h, --help | 显示帮助信息 | - |
| -p, --port <port> | 设置消息代理端口 | 9000 |
| -m, --monitor-port <port> | 设置监控服务器端口 | 8080 |
| -t, --threads <num> | 设置 IO 线程数 | 8 |
| -v, --version | 显示版本信息 | - |

### 示例

```bash
# 默认配置启动
./iot-messaging-proxy

# 自定义端口和线程数
./iot-messaging-proxy -p 9000 -m 8080 -t 16
```

## Web 监控界面

系统启动后，可以通过浏览器访问监控界面：

```
http://localhost:8080
```

监控界面提供以下功能：
- 实时显示当前连接数、总消息数、压缩效率等统计信息
- 消息优先级分布图表
- 消息流量统计图表
- 终端类型分布图表
- 压缩效率趋势图表
- 终端列表（支持搜索和过滤）

## API 接口

### 获取系统状态
```
GET /api/status
```

响应示例：
```json
{
  "status": "ok",
  "timestamp": 1234567890123,
  "totalConnections": 150000,
  "currentConnections": 145230,
  "totalMessages": 500000,
  "bytesSent": 104857600,
  "bytesReceived": 83886080
}
```

### 获取统计信息
```
GET /api/statistics
```

响应示例：
```json
{
  "status": "ok",
  "totalMessages": 500000,
  "messagesByPriority": {
    "low": 100000,
    "medium": 250000,
    "high": 100000,
    "emergency": 50000
  },
  "compressedMessages": 450000,
  "avgCompressionRatio": 0.65,
  "bytesSent": 104857600,
  "bytesReceived": 83886080
}
```

### 获取终端列表
```
GET /api/terminals
```

响应示例：
```json
{
  "status": "ok",
  "total": 145230,
  "terminals": [
    {
      "id": "VEHICLE_00001",
      "type": 0,
      "connected": true,
      "latitude": 39.9042,
      "longitude": 116.4074,
      "lastActive": 1234567890123
    }
  ]
}
```

## 开发说明

### 目录结构

```
iot-messaging-proxy/
├─ include/
│  └─ iot-proxy/
│     ├─ IoTMessageProxy.h
│     ├─ GeoRouter.h
│     └─ MonitorServer.h
├─ src/
│  ├─ server/
│  │  └─ IoTMessageProxy.cc
│  ├─ router/
│  │  └─ GeoRouter.cc
│  ├─ monitoring/
│  │  └─ MonitorServer.cc
│  └─ main.cc
├─ web/
│  └─ public/
│     ├─ index.html
│     ├─ styles.css
│     └─ app.js
├─ examples/
│  ├─ vehicle/
│  ├─ roadside/
│  └─ cloud/
├─ tests/
├─ build/
├─ CMakeLists.txt
└─ README.md
```

### 主要类说明

#### IoTMessageProxy
核心消息代理类，负责：
- 连接管理
- 消息接收和发送
- 优先级消息调度
- 消息压缩和解压缩
- 统计信息收集

#### GeoRouter
地理位置路由类，负责：
- 终端位置管理
- 基于位置的消息路由
- 区域广播
- 离线消息缓存和补发

#### MonitorServer
Web 监控服务器类，负责：
- HTTP 请求处理
- API 接口提供
- 静态文件服务

## 性能测试

### 测试环境
- CPU: Intel Xeon E5-2680 v4 (14核)
- 内存: 64GB
- 网络: 10Gbps

### 测试结果
- 最大并发连接数: 180,000+（稳定运行）
- 紧急消息延迟: 平均 25ms，最大 45ms
- 普通消息延迟: 平均 80ms，最大 160ms
- 消息处理能力: 100,000+ 消息/秒
- 压缩效率: 平均 65%（zlib 压缩）

## 许可证

MIT License

## 贡献

欢迎提交 Issue 和 Pull Request！

## 联系方式

如有问题或建议，请通过以下方式联系：
- 邮箱: contact@iot-proxy.com
- GitHub: https://github.com/iot-proxy/iot-messaging-proxy
