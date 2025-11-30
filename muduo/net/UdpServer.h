// Copyright 2010, Shuo Chen.  All rights reserved.
// http://code.google.com/p/muduo/
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

// Author: Shuo Chen (chenshuo at chenshuo dot com)
//
// This is a public header file, it must only include public header files.

#ifndef MUDUO_NET_UDPSERVER_H
#define MUDUO_NET_UDPSERVER_H

#include "muduo/base/Atomic.h"
#include "muduo/base/Types.h"
#include "muduo/net/Callbacks.h"
#include "muduo/net/Buffer.h"
#include "muduo/net/InetAddress.h"

#include <functional>
#include <memory>

namespace muduo
{
namespace net
{

class EventLoop;
class Socket;
class Channel;

///
/// UDP server, supports single-threaded and thread-pool models.
///
class UdpServer : noncopyable
{
 public:
  typedef std::function<void(EventLoop*)> ThreadInitCallback;
  enum Option
  {
    kNoReusePort,
    kReusePort,
  };

  UdpServer(EventLoop* loop,
            const InetAddress& listenAddr,
            const string& nameArg,
            Option option = kNoReusePort);
  ~UdpServer();  // force out-line dtor, for std::unique_ptr members.

  const string& ipPort() const { return ipPort_; }
  const string& name() const { return name_; }
  EventLoop* getLoop() const { return loop_; }

  /// Set the number of threads for handling input.
  ///
  /// Must be called before @c start
  /// @param numThreads
  /// - 0 means all I/O in loop's thread, no thread will created.
  ///   this is the default value.
  /// - N means a thread pool with N threads, incoming datagrams
  ///   are assigned on a round-robin basis.
  void setThreadNum(int numThreads);
  void setThreadInitCallback(const ThreadInitCallback& cb)
  { threadInitCallback_ = cb; }

  /// Starts the server if it's not listening.
  ///
  /// It's harmless to call it multiple times.
  /// Thread safe.
  void start();

  /// Set message callback.
  /// Not thread safe.
  void setMessageCallback(const std::function<void(EventLoop*, const BufferPtr&, const InetAddress&, Timestamp)>& cb)
  { messageCallback_ = cb; }

  /// Set write complete callback.
  /// Not thread safe.
  void setWriteCompleteCallback(const WriteCompleteCallback& cb)
  { writeCompleteCallback_ = cb; }

  /// Send message to the given address.
  void sendTo(const void* data, size_t len, const InetAddress& to);
  void sendTo(const BufferPtr& buf, const InetAddress& to);

 private:
  void handleRead(Timestamp receiveTime);
  void handleWrite();
  void handleError();

  EventLoop* loop_;  // the main loop
  const string ipPort_;
  const string name_;
  std::unique_ptr<Socket> socket_;
  std::unique_ptr<Channel> channel_;
  std::shared_ptr<EventLoopThreadPool> threadPool_;
  std::function<void(EventLoop*, const BufferPtr&, const InetAddress&, Timestamp)> messageCallback_;
  WriteCompleteCallback writeCompleteCallback_;
  ThreadInitCallback threadInitCallback_;
  AtomicInt32 started_;
};

}  // namespace net
}  // namespace muduo

#endif  // MUDUO_NET_UDPSERVER_H
