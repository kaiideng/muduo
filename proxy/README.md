# 消息转发代理 (Message Proxy)

基于muduo网络库开发的高性能消息转发代理，支持双向通信、主题订阅/发布、消息缓存与补发，以及跨代理节点的消息路由。

## 功能特性

### 核心功能
- **双向通信**：支持客户端与代理之间的双向数据传输
- **主题订阅/发布**：客户端可以订阅感兴趣的主题，发布者可以向特定主题发布消息
- **消息缓存与补发**：当客户端连接断开时，代理会缓存未送达的消息，客户端重连后会有序补发
- **跨代理节点路由**：支持多个代理节点组成集群，实现消息的跨节点路由
- **消息去重**：确保同一主题的消息在多代理间不重复投递

### 性能特性
- **高并发**：支持同时维护10万+ TCP长连接
- **低延迟**：单条消息转发延迟不超过50ms
- **高效缓存**：采用内存缓存未送达的消息，最多缓存1000条/客户端

## 系统架构

### 组件结构
- **MessageProxy**：代理服务器核心组件，负责处理客户端连接、消息转发、主题管理等
- **ClientContext**：客户端连接上下文，维护客户端的连接状态、订阅主题和未送达消息队列
- **ClientExample**：客户端示例，用于演示如何与代理服务器进行交互

### 数据结构
- **Message**：消息结构，包含消息ID、主题、内容和时间戳
- **ProxyNode**：代理节点信息，包含节点ID和地址

## 构建与运行

### 环境要求
- C++11或更高版本
- CMake 3.10或更高版本
- muduo网络库
- Boost库

### 构建步骤
1. 克隆或下载项目代码到本地
2. 创建构建目录：
   ```bash
   mkdir build
   cd build
   ```
3. 运行CMake生成构建文件：
   ```bash
   cmake ..
   ```
4. 编译项目：
   ```bash
   make
   ```

### 运行代理服务器
```bash
./message_proxy <ip> <port>
```
其中，`<ip>`是代理服务器监听的IP地址，`<port>`是监听的端口号。

例如：
```bash
./message_proxy 127.0.0.1 8888
```

### 运行客户端示例
```bash
./client_example <ip> <port>
```
其中，`<ip>`是代理服务器的IP地址，`<port>`是代理服务器的端口号。

例如：
```bash
./client_example 127.0.0.1 8888
```

## 协议格式

### 客户端命令
- **订阅主题**：`SUBSCRIBE <topic>`
  例如：`SUBSCRIBE topic1`

- **取消订阅**：`UNSUBSCRIBE <topic>`
  例如：`UNSUBSCRIBE topic1`

- **发布消息**：`PUBLISH <id> <topic> <content>`
  例如：`PUBLISH msg1 topic1 Hello, this is a test message.`

### 服务器响应
- **消息推送**：`MESSAGE <id> <topic> <content>`
  例如：`MESSAGE msg1 topic1 Hello, this is a test message.`

## 代码示例

### 代理服务器主函数
```cpp
int main(int argc, char* argv[]) {
    Logger::setLogLevel(Logger::INFO);
    TimeZone tz(TimeZone::local());
    Logger::setTimeZone(tz);

    if (argc != 3) {
        std::cerr << "Usage: " << argv[0] << " <ip> <port>" << std::endl;
        return 1;
    }

    std::string ip = argv[1];
    uint16_t port = static_cast<uint16_t>(std::stoi(argv[2]));

    EventLoop loop;
    InetAddress listenAddr(ip, port);
    MessageProxy proxy(&loop, listenAddr);

    proxy.start();
    loop.loop();

    return 0;
}
```

### 客户端示例
```cpp
int main(int argc, char* argv[]) {
    Logger::setLogLevel(Logger::INFO);
    TimeZone tz(TimeZone::local());
    Logger::setTimeZone(tz);

    if (argc != 3) {
        std::cerr << "Usage: " << argv[0] << " <ip> <port>" << std::endl;
        return 1;
    }

    std::string ip = argv[1];
    uint16_t port = static_cast<uint16_t>(std::stoi(argv[2]));

    EventLoop loop;
    InetAddress serverAddr(ip, port);
    ClientExample client(&loop, serverAddr);

    client.setMessageCallback([](const std::string& message) {
        std::cout << "Received: " << message << std::endl;
    });

    client.connect();

    std::thread loopThread([&loop]() {
        loop.loop();
    });

    std::this_thread::sleep_for(std::chrono::seconds(1));

    client.sendCommand("SUBSCRIBE topic1");
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    client.sendCommand("PUBLISH msg1 topic1 Hello, this is a test message.");
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    client.sendCommand("UNSUBSCRIBE topic1");
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    client.sendCommand("PUBLISH msg2 topic1 This message should not be received.");
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    client.disconnect();
    std::this_thread::sleep_for(std::chrono::seconds(1));

    loop.quit();
    loopThread.join();

    return 0;
}
```

## 性能优化

### 内存管理
- 采用对象池技术管理客户端上下文和消息对象，减少内存分配和释放的开销
- 限制每个客户端的未送达消息缓存数量（最多1000条），防止内存溢出

### 网络优化
- 使用muduo的高效事件循环机制，支持高并发连接
- 采用零拷贝技术减少数据传输的开销
- 对消息进行批量处理，减少系统调用的次数

### 算法优化
- 采用哈希表存储客户端连接和主题订阅关系，实现O(1)时间复杂度的查找和更新
- 对跨代理节点的消息路由采用一致性哈希算法，实现负载均衡和高效路由

## 扩展功能

### 持久化存储
- 可以将未送达的消息持久化到磁盘或数据库中，防止代理重启时消息丢失

### 认证与授权
- 可以添加客户端认证和授权机制，确保只有合法的客户端才能连接到代理服务器

### 监控与统计
- 可以添加监控和统计功能，实时监控代理服务器的性能指标（如连接数、消息吞吐量、延迟等）

### 消息过滤
- 可以添加消息过滤功能，允许客户端根据特定条件过滤收到的消息

## 注意事项

1. **消息ID唯一性**：发布消息时，消息ID必须唯一，否则代理会将其视为重复消息并忽略
2. **主题名称限制**：主题名称只能包含字母、数字和下划线，不能包含空格和特殊字符
3. **消息大小限制**：单条消息的大小不能超过代理服务器的配置限制（默认不限制，但实际受内存大小限制）
4. **连接超时**：代理服务器会定期清理空闲连接，客户端需要保持心跳来维持连接

## 许可证

本项目采用MIT许可证，详见LICENSE文件。
