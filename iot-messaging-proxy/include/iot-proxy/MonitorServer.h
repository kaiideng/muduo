#ifndef MONITOR_SERVER_H
#define MONITOR_SERVER_H

#include "muduo/base/noncopyable.h"
#include "muduo/net/TcpServer.h"
#include "muduo/net/EventLoop.h"
#include "muduo/net/InetAddress.h"
#include "iot-proxy/IoTMessageProxy.h"
#include <string>
#include <memory>
#include <functional>

namespace iot {

class IoTMessageProxy;

// Web监控服务器
class MonitorServer : public muduo::noncopyable {
public:
  typedef std::shared_ptr<MonitorServer> Ptr;
  
  MonitorServer(muduo::net::EventLoop* loop,
                const muduo::net::InetAddress& listenAddr,
                IoTMessageProxy* messageProxy);
  
  ~MonitorServer();
  
  void start();
  void stop();
  
  // 设置静态文件目录
  void setStaticFileDirectory(const std::string& dir) {
    staticFileDir_ = dir;
  }
  
private:
  void onConnection(const muduo::net::TcpConnectionPtr& conn);
  void onMessage(const muduo::net::TcpConnectionPtr& conn,
                 muduo::net::Buffer* buf,
                 muduo::Timestamp receiveTime);
  
  // 处理HTTP请求
  void handleHttpRequest(const muduo::net::TcpConnectionPtr& conn,
                         const std::string& request);
  
  // 路由HTTP请求
  void routeRequest(const muduo::net::TcpConnectionPtr& conn,
                    const std::string& path,
                    const std::string& method);
  
  // API处理函数
  void handleApiStatus(const muduo::net::TcpConnectionPtr& conn);
  void handleApiTerminals(const muduo::net::TcpConnectionPtr& conn);
  void handleApiStatistics(const muduo::net::TcpConnectionPtr& conn);
  void handleApiMessageQueue(const muduo::net::TcpConnectionPtr& conn);
  
  // 发送HTTP响应
  void sendHttpResponse(const muduo::net::TcpConnectionPtr& conn,
                        int statusCode,
                        const std::string& statusMessage,
                        const std::string& contentType,
                        const std::string& content);
  
  // 发送静态文件
  void sendStaticFile(const muduo::net::TcpConnectionPtr& conn,
                      const std::string& filePath);
  
  // 获取MIME类型
  std::string getMimeType(const std::string& filePath) const;
  
  // 读取文件内容
  bool readFile(const std::string& filePath,
                std::string& content) const;
  
  // 生成JSON响应
  std::string createJsonResponse(const std::string& data) const;
  std::string createErrorResponse(int errorCode,
                                  const std::string& message) const;
  
  muduo::net::TcpServer server_;
  muduo::net::EventLoop* loop_;
  IoTMessageProxy* messageProxy_;
  std::string staticFileDir_;
};

} // namespace iot

#endif // MONITOR_SERVER_H
