// Copyright 2010, Shuo Chen.  All rights reserved.
// http://code.google.com/p/muduo/
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

// Author: Shuo Chen (chenshuo at chenshuo dot com)

#include "muduo/net/UdpServer.h"

#include "muduo/base/Logging.h"
#include "muduo/net/EventLoop.h"
#include "muduo/net/EventLoopThreadPool.h"
#include "muduo/net/Socket.h"
#include "muduo/net/SocketsOps.h"
#include "muduo/net/Channel.h"
#include "muduo/net/Buffer.h"

#include <stdio.h>  // snprintf
#include <unistd.h> // read, write
#include <errno.h>
#include <sys/socket.h>

using namespace muduo;
using namespace muduo::net;

UdpServer::UdpServer(EventLoop* loop,
                     const InetAddress& listenAddr,
                     const string& nameArg,
                     Option option)
  : loop_(CHECK_NOTNULL(loop)),
    ipPort_(listenAddr.toIpPort()),
    name_(nameArg),
    socket_(new Socket(sockets::createNonblockingOrDie(listenAddr.family()))),
    channel_(new Channel(loop, socket_->fd())),
    threadPool_(new EventLoopThreadPool(loop, name_)),
    started_(0)
{
  socket_->setReuseAddr(true);
  if (option == kReusePort)
  {
    socket_->setReusePort(true);
  }
  socket_->bindAddress(listenAddr);
  channel_->setReadCallback(
      std::bind(&UdpServer::handleRead, this, _1));
  channel_->setWriteCallback(
      std::bind(&UdpServer::handleWrite, this));
  channel_->setErrorCallback(
      std::bind(&UdpServer::handleError, this));
}

UdpServer::~UdpServer()
{
  loop_->assertInLoopThread();
  LOG_TRACE << "UdpServer::~UdpServer [" << name_ << "] destructing";
  channel_->disableAll();
  channel_->remove();
}

void UdpServer::setThreadNum(int numThreads)
{
  assert(0 <= numThreads);
  threadPool_->setThreadNum(numThreads);
}

void UdpServer::start()
{
  if (started_.getAndSet(1) == 0)
  {
    threadPool_->start(threadInitCallback_);

    assert(!channel_->isReading());
    loop_->runInLoop(
        std::bind(&Channel::enableReading, channel_.get()));
  }
}

void UdpServer::handleRead(Timestamp receiveTime)
{
  loop_->assertInLoopThread();
  char buf[65536];
  struct sockaddr_in6 peerAddr;
  socklen_t addrLen = sizeof peerAddr;
  ssize_t n = ::recvfrom(socket_->fd(), buf, sizeof buf, 0,
                         sockets::sockaddr_cast(&peerAddr), &addrLen);
  if (n > 0)
  {
    BufferPtr buffer(new Buffer);
    buffer->append(buf, n);
    InetAddress peer(peerAddr);
    if (messageCallback_)
    {
      EventLoop* ioLoop = threadPool_->getNextLoop();
      ioLoop->runInLoop(
          std::bind(messageCallback_, ioLoop, buffer, peer, receiveTime));
    }
  }
  else if (n == 0)
  {
    LOG_WARN << "UdpServer::handleRead [" << name_ << "] EOF received";
  }
  else
  {
    LOG_SYSERR << "UdpServer::handleRead [" << name_ << "] recvfrom error";
  }
}

void UdpServer::handleWrite()
{
  loop_->assertInLoopThread();
  if (channel_->isWriting())
  {
    // UDP write is usually non-blocking and doesn't need buffering
    // If we need to support large writes, we should add a send buffer
    LOG_WARN << "UdpServer::handleWrite [" << name_ << "] called but not implemented";
  }
}

void UdpServer::handleError()
{
  loop_->assertInLoopThread();
  int err = sockets::getSocketError(socket_->fd());
  LOG_SYSERR << "UdpServer::handleError [" << name_ << "] - SO_ERROR = " << err << " " << strerror_tl(err);
}

void UdpServer::sendTo(const void* data, size_t len, const InetAddress& to)
{
  loop_->runInLoop(
      std::bind(&UdpServer::sendToInLoop, this, data, len, to));
}

void UdpServer::sendTo(const BufferPtr& buf, const InetAddress& to)
{
  sendTo(buf->peek(), buf->readableBytes(), to);
  buf->retrieveAll();
}

void UdpServer::sendToInLoop(const void* data, size_t len, const InetAddress& to)
{
  loop_->assertInLoopThread();
  ssize_t n = ::sendto(socket_->fd(), data, len, 0,
                       to.getSockAddr(), to.getSockAddrLen());
  if (n < 0)
  {
    LOG_SYSERR << "UdpServer::sendToInLoop [" << name_ << "] sendto error";
  }
  if (writeCompleteCallback_ && n == static_cast<ssize_t>(len))
  {
    loop_->queueInLoop(
        std::bind(writeCompleteCallback_, loop_));
  }
}
