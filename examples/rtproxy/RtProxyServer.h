#ifndef MUDUO_EXAMPLES_RTPROXY_RTPROXYSERVER_H
#define MUDUO_EXAMPLES_RTPROXY_RTPROXYSERVER_H

#include "muduo/base/noncopyable.h"
#include "muduo/net/TcpServer.h"
#include "muduo/net/EventLoop.h"
#include "muduo/base/Atomic.h"
#include "muduo/base/Mutex.h"
#include <map>
#include <unordered_map>
#include <string>

namespace muduo {
namespace net {

class RtProxyServer : noncopyable {
public:
  RtProxyServer(EventLoop* loop, const InetAddress& listenAddr, int threadNum = 4);
  ~RtProxyServer();

  void start();

  // 统计信息
  struct Stats {
    AtomicInt64 totalConnections;
    AtomicInt64 activeConnections;
    AtomicInt64 totalAudioPackets;
    AtomicInt64 totalVideoPackets;
    AtomicInt64 totalTextMessages;
    AtomicInt64 retransmittedPackets;
    AtomicInt64 droppedPackets;
    AtomicInt64 textMessageDelay;
    AtomicInt64 audioPacketDelay;
    AtomicInt64 videoPacketDelay;
  };

  const Stats& stats() const { return stats_; }

private:
  void onConnection(const TcpConnectionPtr& conn);
  void onMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp receiveTime);
  void removeConnection(const TcpConnectionPtr& conn);

  EventLoop* loop_;
  TcpServer server_;
  Stats stats_;

  // 连接管理
  typedef std::map<std::string, TcpConnectionPtr> ConnectionMap;
  MutexLock connectionsMutex_;
  ConnectionMap connections_ GUARDED_BY(connectionsMutex_);

  // 客户端到服务器的映射
  typedef std::unordered_map<std::string, std::string> ClientServerMap;
  MutexLock clientServerMutex_;
  ClientServerMap clientServerMap_ GUARDED_BY(clientServerMutex_);
};

} // namespace net
} // namespace muduo

#endif // MUDUO_EXAMPLES_RTPROXY_RTPROXYSERVER_H
