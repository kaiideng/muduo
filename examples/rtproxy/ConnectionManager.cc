#include "examples/rtproxy/ConnectionManager.h"
#include "muduo/base/Timestamp.h"
#include <chrono>

using namespace muduo;
using namespace muduo::net;

ConnectionManager::ConnectionManager() {
}

ConnectionManager::~ConnectionManager() {
}

bool ConnectionManager::isConnectionTimeout(const ConnectionState& state, int timeoutSeconds) const {
  Timestamp now = Timestamp::now();
  int64_t diff = now.microSecondsSinceEpoch() - state.lastHeartbeat.microSecondsSinceEpoch();
  int64_t timeoutMicroSeconds = static_cast<int64_t>(timeoutSeconds) * 1000 * 1000;
  
  return diff > timeoutMicroSeconds;
}

void ConnectionManager::updateHeartbeat(ConnectionState& state) {
  state.lastHeartbeat = Timestamp::now();
}

ConnectionType ConnectionManager::getConnectionType(const ConnectionState& state) const {
  return state.type;
}

void ConnectionManager::setConnectionType(ConnectionState& state, ConnectionType type, const std::string& id) {
  state.type = type;
  state.id = id;
}
