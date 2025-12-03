// Copyright 2023, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include "WebMonitorServer.h"
#include <muduo/base/Logging.h>
#include <muduo/net/HttpRequest.h>
#include <muduo/net/HttpResponse.h>
#include <muduo/net/Buffer.h>
#include <fstream>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>
#include "Monitor.h"

namespace gateway
{

WebMonitorServer::WebMonitorServer(muduo::net::EventLoop* loop, const muduo::net::InetAddress& listenAddr,
                                 const MonitorDataCallback& dataCallback)
    : loop_(loop),
      server_(loop, listenAddr, "WebMonitorServer"),
      dataCallback_(dataCallback),
      documentRoot_("web")
{
    server_.setHttpCallback(std::bind(&WebMonitorServer::onRequest, this, std::placeholders::_1, std::placeholders::_2));
}

WebMonitorServer::~WebMonitorServer()
{
}

void WebMonitorServer::start()
{
    server_.start();
    LOG_INFO << "Web monitor server started on " << server_.ipPort();
}

void WebMonitorServer::onRequest(const muduo::net::HttpRequest& req, muduo::net::HttpResponse* resp)
{
    const std::string& path = req.path();

    LOG_DEBUG << "Web request: " << path;

    if (path == "/" || path == "/index.html")
    {
        handleStaticFileRequest("/index.html", resp);
    }
    else if (path.find("/api/") == 0)
    {
        handleApiRequest(path, resp);
    }
    else if (path.find("/static/") == 0)
    {
        handleStaticFileRequest(path, resp);
    }
    else
    {
        resp->setStatusCode(muduo::net::HttpResponse::k404NotFound);
        resp->setStatusMessage("Not Found");
        resp->setCloseConnection(true);
    }
}

void WebMonitorServer::handleApiRequest(const std::string& path, muduo::net::HttpResponse* resp)
{
    resp->setContentType("application/json");
    resp->addHeader("Access-Control-Allow-Origin", "*");
    resp->addHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
    resp->addHeader("Access-Control-Allow-Headers", "Content-Type");

    MonitorData data = dataCallback_();

    if (path == "/api/monitor")
    {
        handleMonitorDataApi(resp);
    }
    else if (path == "/api/connections")
    {
        handleConnectionStatsApi(resp);
    }
    else if (path == "/api/messages")
    {
        handleMessageStatsApi(resp);
    }
    else if (path == "/api/cluster")
    {
        handleClusterStatsApi(resp);
    }
    else if (path == "/api/fragments")
    {
        handleFragmentStatsApi(resp);
    }
    else
    {
        resp->setStatusCode(muduo::net::HttpResponse::k404NotFound);
        resp->setStatusMessage("Not Found");
        nlohmann::json j;
        j["error"] = "API endpoint not found";
        resp->setBody(j.dump());
    }
}

void WebMonitorServer::handleStaticFileRequest(const std::string& path, muduo::net::HttpResponse* resp)
{
    std::string filePath = documentRoot_ + path;

    if (!isStaticFileExist(filePath))
    {
        resp->setStatusCode(muduo::net::HttpResponse::k404NotFound);
        resp->setStatusMessage("Not Found");
        resp->setCloseConnection(true);
        return;
    }

    // 尝试从缓存加载文件
    std::string fileContent;
    {
        MutexLockGuard lock(cacheMutex_);
        auto it = staticFileCache_.find(filePath);
        if (it != staticFileCache_.end())
        {
            fileContent = it->second;
        }
        else
        {
            fileContent = loadStaticFile(filePath);
            staticFileCache_[filePath] = fileContent;
        }
    }

    resp->setStatusCode(muduo::net::HttpResponse::k200Ok);
    resp->setStatusMessage("OK");
    resp->setContentType(getContentType(filePath));
    resp->setBody(fileContent);
}

void WebMonitorServer::handleMonitorDataApi(muduo::net::HttpResponse* resp)
{
    MonitorData data = dataCallback_();
    resp->setStatusCode(muduo::net::HttpResponse::k200Ok);
    resp->setStatusMessage("OK");
    resp->setBody(data.toJson().dump());
}

void WebMonitorServer::handleConnectionStatsApi(muduo::net::HttpResponse* resp)
{
    MonitorData data = dataCallback_();
    nlohmann::json j = data.connectionStats;
    resp->setStatusCode(muduo::net::HttpResponse::k200Ok);
    resp->setStatusMessage("OK");
    resp->setBody(j.dump());
}

void WebMonitorServer::handleMessageStatsApi(muduo::net::HttpResponse* resp)
{
    MonitorData data = dataCallback_();
    nlohmann::json j = data.messageStats;
    resp->setStatusCode(muduo::net::HttpResponse::k200Ok);
    resp->setStatusMessage("OK");
    resp->setBody(j.dump());
}

void WebMonitorServer::handleClusterStatsApi(muduo::net::HttpResponse* resp)
{
    MonitorData data = dataCallback_();
    nlohmann::json j = data.clusterStats;
    resp->setStatusCode(muduo::net::HttpResponse::k200Ok);
    resp->setStatusMessage("OK");
    resp->setBody(j.dump());
}

void WebMonitorServer::handleFragmentStatsApi(muduo::net::HttpResponse* resp)
{
    MonitorData data = dataCallback_();
    nlohmann::json j = data.fragmentStats;
    resp->setStatusCode(muduo::net::HttpResponse::k200Ok);
    resp->setStatusMessage("OK");
    resp->setBody(j.dump());
}

std::string WebMonitorServer::loadStaticFile(const std::string& path) const
{
    std::ifstream file(path, std::ios::in | std::ios::binary);
    if (!file.is_open())
    {
        LOG_WARN << "Failed to open static file: " << path;
        return "";
    }

    std::stringstream ss;
    ss << file.rdbuf();
    return ss.str();
}

bool WebMonitorServer::isStaticFileExist(const std::string& path) const
{
    struct stat buffer;
    return (stat(path.c_str(), &buffer) == 0 && S_ISREG(buffer.st_mode));
}

std::string WebMonitorServer::getContentType(const std::string& path) const
{
    if (path.find(".html") != std::string::npos)
    {
        return "text/html";
    }
    else if (path.find(".css") != std::string::npos)
    {
        return "text/css";
    }
    else if (path.find(".js") != std::string::npos)
    {
        return "application/javascript";
    }
    else if (path.find(".json") != std::string::npos)
    {
        return "application/json";
    }
    else if (path.find(".png") != std::string::npos)
    {
        return "image/png";
    }
    else if (path.find(".jpg") != std::string::npos || path.find(".jpeg") != std::string::npos)
    {
        return "image/jpeg";
    }
    else if (path.find(".gif") != std::string::npos)
    {
        return "image/gif";
    }
    else if (path.find(".svg") != std::string::npos)
    {
        return "image/svg+xml";
    }
    else if (path.find(".ico") != std::string::npos)
    {
        return "image/x-icon";
    }

    return "application/octet-stream";
}

} // namespace gateway
