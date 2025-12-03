// Copyright 2023, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#ifndef GATEWAY_WEBMONITORSERVER_H
#define GATEWAY_WEBMONITORSERVER_H

#include <muduo/net/HttpServer.h>
#include <muduo/net/EventLoop.h>
#include <muduo/base/Mutex.h>
#include <unordered_map>
#include <string>
#include <vector>
#include "Monitor.h"

namespace gateway
{

class WebMonitorServer : noncopyable
{
private:
    typedef std::function<MonitorData()> MonitorDataCallback;

public:
    WebMonitorServer(muduo::net::EventLoop* loop, const muduo::net::InetAddress& listenAddr,
                     const MonitorDataCallback& dataCallback);
    ~WebMonitorServer();

    void start();

private:
    void onRequest(const muduo::net::HttpRequest& req, muduo::net::HttpResponse* resp);
    void handleApiRequest(const std::string& path, muduo::net::HttpResponse* resp);
    void handleStaticFileRequest(const std::string& path, muduo::net::HttpResponse* resp);

    // API处理函数
    void handleMonitorDataApi(muduo::net::HttpResponse* resp);
    void handleConnectionStatsApi(muduo::net::HttpResponse* resp);
    void handleMessageStatsApi(muduo::net::HttpResponse* resp);
    void handleClusterStatsApi(muduo::net::HttpResponse* resp);
    void handleFragmentStatsApi(muduo::net::HttpResponse* resp);

    // 加载静态文件
    std::string loadStaticFile(const std::string& path) const;
    bool isStaticFileExist(const std::string& path) const;
    std::string getContentType(const std::string& path) const;

    muduo::net::EventLoop* loop_;
    muduo::net::HttpServer server_;
    MonitorDataCallback dataCallback_;
    std::string documentRoot_;

    // 静态文件缓存
    mutable MutexLock cacheMutex_;
    std::unordered_map<std::string, std::string> staticFileCache_ GUARDED_BY(cacheMutex_);
};

} // namespace gateway

#endif // GATEWAY_WEBMONITORSERVER_H
