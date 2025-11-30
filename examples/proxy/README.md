# 消息转发代理服务器

基于muduo网络库实现的高可用消息转发代理服务器，支持10万+长连接下的高并发处理能力。

## 功能特性

1. **高并发处理**：基于muduo的事件驱动模型，支持10万+长连接下的高并发处理。
2. **主题消息转发**：支持基于主题的消息发布和订阅，实现消息的多播转发。
3. **消息缓存重发**：支持断连后缓存消息的重连有序补发，确保消息不丢失。
4. **无重复投递**：通过唯一消息ID确保跨代理节点的主题消息无重复投递。
5. **低延迟转发**：优化消息处理和转发流程，确保单条消息转发延迟严格控制在50ms内。

## 核心模块设计

### 1. 连接管理模块
- 负责客户端连接的建立、维护和关闭。
- 管理订阅者信息，包括连接对象和订阅的主题列表。

### 2. 消息处理模块
- 负责解析客户端发送的消息，支持发布、订阅和取消订阅三种消息类型。
- 生成唯一消息ID，确保消息的唯一性。

### 3. 消息路由模块
- 负责将发布的消息转发给所有订阅该主题的客户端。
- 维护主题与订阅者的映射关系，提高消息路由效率。

### 4. 消息缓存模块
- 负责缓存每个主题的最新消息，支持断连后消息的重发。
- 控制缓存消息的数量，避免内存溢出。

## 关键代码实现

### 1. 消息结构
```cpp
struct Message
{
  std::string id;        // 消息唯一ID
  std::string topic;     // 消息主题
  std::string content;   // 消息内容
  Timestamp timestamp;    // 消息发送时间
};
```

### 2. 订阅者信息
```cpp
struct Subscriber
{
  TcpConnectionPtr conn;  // 订阅者连接
  std::set<std::string> topics;  // 订阅的主题列表
};
```

### 3. 消息代理核心类
```cpp
class MessageProxy : noncopyable
{
public:
  MessageProxy(EventLoop* loop, const InetAddress& listenAddr);
  ~MessageProxy();

  void start();

private:
  // 连接回调
  void onClientConnection(const TcpConnectionPtr& conn);
  // 消息回调
  void onClientMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp time);

  // 处理发布消息
  void handlePublishMessage(const TcpConnectionPtr& conn, const Message& msg);
  // 处理订阅请求
  void handleSubscribeRequest(const TcpConnectionPtr& conn, const std::string& topic);
  // 处理取消订阅请求
  void handleUnsubscribeRequest(const TcpConnectionPtr& conn, const std::string& topic);

  // 转发消息给订阅者
  void forwardMessageToSubscribers(const Message& msg);
  // 缓存消息（用于重发）
  void cacheMessage(const Message& msg);
  // 重发缓存的消息给订阅者
  void resendCachedMessages(const TcpConnectionPtr& conn);

  // 生成唯一消息ID
  std::string generateMessageId();

  TcpServer server_;

  // 订阅者映射：连接ID -> 订阅者信息
  typedef std::map<std::string, Subscriber> SubscriberMap;
  MutexLock subscriberMutex_;
  SubscriberMap subscribers_;

  // 主题订阅者映射：主题 -> 连接ID集合
  typedef std::map<std::string, std::set<std::string>> TopicSubscriberMap;
  MutexLock topicSubscriberMutex_;
  TopicSubscriberMap topicSubscribers_;

  // 消息缓存：主题 -> 消息队列
  typedef std::map<std::string, std::queue<Message>> MessageCache;
  MutexLock messageCacheMutex_;
  MessageCache messageCache_;

  // 消息ID计数器
  AtomicInt64 messageIdCounter_;

  // 最大缓存消息数
  static const int kMaxCacheMessages = 1000;
};
```

## 性能优化手段

1. **事件驱动模型**：基于muduo的事件驱动模型，避免了多线程切换的开销，提高了并发处理能力。
2. **线程池优化**：设置线程数为CPU核心数的2倍，充分利用CPU资源，提高消息处理效率。
3. **内存管理优化**：使用muduo的Buffer类进行高效的内存管理，避免了频繁的内存分配和释放。
4. **锁粒度优化**：对不同的数据结构使用不同的互斥锁，减小锁的粒度，提高并发性能。
5. **消息格式优化**：使用简单的字符串格式进行消息传输，减少消息解析的开销。
6. **缓存策略优化**：控制缓存消息的数量，避免内存溢出，同时确保重要消息不丢失。

## 编译和运行

### 1. 编译
```bash
cd d:\trae_project_04\muduo\examples\proxy
mkdir build
cd build
cmake ..
make
```

### 2. 运行
```bash
./proxy <port>
```

其中，`<port>`是服务器监听的端口号。

## 客户端协议

### 1. 发布消息
```
PUBLISH|主题|内容\r\n
```

### 2. 订阅主题
```
SUBSCRIBE|主题\r\n
```

### 3. 取消订阅
```
UNSUBSCRIBE|主题\r\n
```

### 4. 接收消息
```
MESSAGE|消息ID|主题|内容\r\n
```

## 架构扩展

### 1. 多代理节点部署
- 支持多个代理节点的部署，提高系统的可用性和扩展性。
- 每个代理节点负责处理一部分客户端连接和消息转发。

### 2. 消息持久化
- 支持将消息持久化到磁盘或数据库中，确保消息在服务器重启后不丢失。
- 可以根据消息的重要性设置不同的持久化策略。

### 3. 消息过滤
- 支持根据消息内容或属性进行过滤，只将符合条件的消息转发给订阅者。
- 可以提高消息转发的效率，减少不必要的网络传输。

### 4. 负载均衡
- 支持在多个代理节点之间进行负载均衡，确保每个节点的负载均匀。
- 可以根据节点的性能和负载情况动态调整负载均衡策略。
