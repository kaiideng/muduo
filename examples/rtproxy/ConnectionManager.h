#ifndef MUDUO_EXAMPLES_RTPROXY_CONNECTIONMANAGER_H
#define MUDUO_EXAMPLES_RTPROXY_CONNECTIONMANAGER_H

#include "muduo/base/noncopyable.h"
#include "muduo/base/Timestamp.h"
#include <string>

namespace muduo {
namespace net {

enum class ConnectionType {
  kUnknown = 0,
  kClient = 1,
  kServer = 2
};

struct ConnectionState {
  ConnectionState() 
    : type(ConnectionType::kUnknown), 
      lastHeartbeat(Timestamp::now()) {} 
  
  ConnectionState(ConnectionType t, const std::string& id = "") 
    : type(t), 
      id(id), 
      lastHeartbeat(Timestamp::now()) {} 
  
  ConnectionType type;
  std::string id;
  Timestamp lastHeartbeat;
};

class ConnectionManager : noncopyable {
public:
  ConnectionManager();
  ~ConnectionManager();

  // 检查连接是否超时
  bool isConnectionTimeout(const ConnectionState& state, int timeoutSeconds) const;
  
  // 更新连接心跳时间
  void updateHeartbeat(ConnectionState& state);
  
  // 获取连接类型
  ConnectionType getConnectionType(const ConnectionState& state) const;
  
  // 设置连接类型和ID
  void setConnectionType(ConnectionState& state, ConnectionType type, const std::string& id = "");
};

} // namespace net
} // namespace muduo

#endif // MUDUO_EXAMPLES_RTPROXY_CONNECTIONMANAGER_H
