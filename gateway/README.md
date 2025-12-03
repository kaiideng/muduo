# 分布式消息网关

基于muduo网络库开发的高性能分布式集群消息中转网关，支持20万+ TCP长连接并发，提供消息按用户分组定向投递、跨集群路由转发、弱网环境下的消息分片传输与断点续传等功能，并配套Web前端可视化监控界面。

## 功能特性

### 核心功能
- **高性能网络通信**: 基于muduo网络库，支持20万+ TCP长连接并发
- **消息分组投递**: 支持消息按用户分组进行定向投递
- **跨集群路由**: 支持多集群部署，实现消息跨集群路由转发
- **消息分片传输**: 自动将大消息分片传输，支持断点续传
- **Web可视化监控**: 实时监控集群负载、消息传输进度及分片补发状态

### 性能指标
- 单条消息端到端延迟 ≤ 80ms
- 分片重组逻辑不阻塞IO线程
- 支持20万+ TCP长连接并发
- 支持大消息传输（最大1MB）

## 技术架构

```
┌─────────────────────────────────────────────────────────┐
│                    分布式消息网关                        │
├─────────────────────────────────────────────────────────┤
│  ┌──────────┐  ┌──────────┐  ┌──────────┐  ┌──────────┐ │
│  │ TCP连接  │  │ 用户组   │  │ 集群管理 │  │ 消息分片 │ │
│  │ 管理     │  │ 管理     │  │ 模块     │  │ 与重组   │ │
│  └──────────┘  └──────────┘  └──────────┘  └──────────┘ │
│  ┌──────────┐  ┌──────────┐  ┌──────────┐  ┌──────────┐ │
│  │ 消息协议 │  │ 负载均衡 │  │ 心跳检测 │  │ 监控模块 │ │
│  │ 解析     │  │ 算法     │  │ 机制     │  │          │ │
│  └──────────┘  └──────────┘  └──────────┘  └──────────┘ │
├─────────────────────────────────────────────────────────┤
│  ┌──────────┐  ┌──────────┐  ┌──────────┐  ┌──────────┐ │
│  │ Web监控  │  │ 统计数据 │  │ 性能优化 │  │ 日志系统 │ │
│  │ 服务器   │  │ 收集     │  │ 策略     │  │          │ │
│  └──────────┘  └──────────┘  └──────────┘  └──────────┘ │
└─────────────────────────────────────────────────────────┘
```

## 消息协议

### 消息结构
```cpp
struct MessageHeader {
    uint32_t magic;           // 魔术字 0xDEADBEEF
    uint32_t length;          // 消息总长度（包括头部）
    uint16_t type;            // 消息类型
    uint16_t checksum;        // 校验和
    uint32_t messageId;       // 消息ID
    uint32_t userId;          // 用户ID
    uint32_t groupId;         // 组ID
    uint64_t timestamp;       // 时间戳
};
```

### 消息类型
- `kUserRegister`: 用户注册
- `kUserUnregister`: 用户注销
- `kUserMessage`: 用户消息
- `kGroupMessage`: 群组消息
- `kMessageFragment`: 消息分片
- `kFragmentAck`: 分片确认
- `kMissingFragmentsRequest`: 缺失分片请求
- `kClusterMessage`: 集群消息
- `kHeartbeat`: 心跳消息

## 安装与编译

### 依赖项
- C++17或更高版本
- muduo网络库
- nlohmann_json库
- CMake 3.10或更高版本

### 编译步骤

1. **安装依赖**
   ```bash
   # 安装muduo库（参考muduo官方文档）
   # 安装nlohmann_json库
   sudo apt-get install nlohmann-json3-dev
   ```

2. **编译项目**
   ```bash
   mkdir build
   cd build
   cmake ..
   make -j4
   ```

3. **安装**
   ```bash
   sudo make install
   ```

## 使用方法

### 启动网关

```bash
# 启动网关，默认端口8888，Web监控端口8080，4个工作线程
./gateway

# 自定义端口和线程数
./gateway <gateway_port> <web_port> <thread_num>
```

### 访问Web监控界面

在浏览器中访问 `http://localhost:8080` 即可查看实时监控数据。

### 集群部署

1. **启动多个网关实例**
   ```bash
   # 节点1
   ./gateway 8888 8080 4
   
   # 节点2
   ./gateway 8889 8081 4
   ```

2. **添加集群节点**
   通过API或配置文件将节点添加到集群中：
   ```bash
   curl -X POST http://localhost:8080/api/cluster/add -d '{"host":"127.0.0.1", "port":8889}'
   ```

## API接口

### 监控API

- `GET /api/monitor`: 获取所有监控数据
- `GET /api/connections`: 获取连接统计
- `GET /api/messages`: 获取消息统计
- `GET /api/cluster`: 获取集群状态
- `GET /api/fragments`: 获取分片状态

### 集群管理API

- `POST /api/cluster/add`: 添加集群节点
- `POST /api/cluster/remove`: 移除集群节点
- `GET /api/cluster/nodes`: 获取所有节点

## 配置文件

配置文件位于 `config/gateway.conf`，支持以下配置项：

```ini
[gateway]
port = 8888
thread_num = 4
max_connections = 200000

[web]
port = 8080
document_root = web

[cluster]
heartbeat_interval = 5000
load_balance_algorithm = round_robin

[message]
max_message_size = 1048576
fragment_size = 65536
reassembly_timeout = 30000
```

## 性能优化

### 网络优化
- 使用muduo的EventLoopThreadPool提高并发处理能力
- 启用TCP_NODELAY选项减少延迟
- 合理设置SO_RCVBUF和SO_SNDBUF缓冲区大小

### 内存优化
- 使用对象池减少内存分配开销
- 消息分片复用缓冲区
- 定期清理过期的分片数据

### 线程模型
- IO线程与工作线程分离
- 分片重组逻辑在工作线程中处理，不阻塞IO线程
- 使用无锁队列进行线程间通信

## 监控与告警

### 监控指标
- 连接统计：当前连接数、总连接数、最大连接数
- 消息统计：消息/秒、平均延迟、最大延迟
- 集群统计：活跃节点数、集群消息数、错误数
- 分片统计：总分片数、重组成功数、缺失请求数

### 告警机制
- 连接数超过阈值告警
- 消息延迟超过阈值告警
- 集群节点故障告警
- 分片丢失率过高告警

## 故障排查

### 常见问题

1. **连接超时**
   - 检查防火墙设置
   - 确认网关服务是否正常运行
   - 检查网络连通性

2. **消息发送失败**
   - 检查消息格式是否正确
   - 确认目标用户或组是否存在
   - 查看日志文件获取详细错误信息

3. **Web界面无法访问**
   - 检查Web服务器端口是否被占用
   - 确认Web静态文件是否正确安装
   - 查看浏览器控制台错误信息

### 日志文件

日志文件位于 `/var/log/gateway/` 目录下：
- `gateway.log`: 主日志文件
- `access.log`: Web访问日志
- `error.log`: 错误日志

## 贡献指南

1. Fork 项目
2. 创建功能分支 (`git checkout -b feature/AmazingFeature`)
3. 提交更改 (`git commit -m 'Add some AmazingFeature'`)
4. 推送到分支 (`git push origin feature/AmazingFeature`)
5. 打开 Pull Request

## 许可证

本项目采用 BSD 许可证 - 查看 [LICENSE](LICENSE) 文件了解详情。

## 联系方式

- 项目维护者：Your Name
- 邮箱：your.email@example.com
- 项目地址：https://github.com/yourusername/distributed-message-gateway
