#include "iot-proxy/GeoRouter.h"
#include "muduo/base/Logging.h"
#include <cmath>
#include <algorithm>
#include <chrono>

using namespace muduo;

namespace iot {

namespace {

const double kEarthRadius = 6371000.0; // 地球平均半径（米）
const double kDegreesToRadians = M_PI / 180.0;
const double kRadiansToDegrees = 180.0 / M_PI;

// 将角度转换为弧度
double toRadians(double degrees) {
  return degrees * kDegreesToRadians;
}

// 将弧度转换为角度
double toDegrees(double radians) {
  return radians * kRadiansToDegrees;
}

// 计算纬度对应的每度距离（米）
double metersPerDegreeLatitude(double latitude) {
  double latRad = toRadians(latitude);
  return 111132.954 - 559.822 * cos(2 * latRad) + 1.175 * cos(4 * latRad);
}

// 计算经度对应的每度距离（米）
double metersPerDegreeLongitude(double latitude) {
  double latRad = toRadians(latitude);
  return 111412.84 * cos(latRad) - 93.5 * cos(3 * latRad) + 0.118 * cos(5 * latRad);
}

} // namespace

GeoRouter::GeoRouter(double gridSize)
  : gridSize_(gridSize),
    earthRadius_(kEarthRadius) {
  LOG_INFO << "GeoRouter initialized with grid size: " << gridSize_ << "m";
}

GeoRouter::~GeoRouter() {
  LOG_INFO << "GeoRouter destroyed";
}

void GeoRouter::registerTerminal(const std::string& terminalId,
                                 TerminalType type,
                                 const Location& location,
                                 bool isConnected) {
  std::lock_guard<std::mutex> lock(mutex_);
  
  TerminalInfo info;
  info.terminalId = terminalId;
  info.type = type;
  info.location = location;
  info.isConnected = isConnected;
  
  terminals_[terminalId] = info;
  
  // 添加到对应的网格
  GeoGrid grid = locationToGrid(location);
  addTerminalToGrid(terminalId, grid);
  
  LOG_DEBUG << "Terminal " << terminalId << " registered at grid (" 
            << grid.gridX << ", " << grid.gridY << ")";
  
  // 如果是刚上线，补发离线消息
  if (isConnected) {
    deliverCachedMessages(terminalId);
  }
}

void GeoRouter::unregisterTerminal(const std::string& terminalId) {
  std::lock_guard<std::mutex> lock(mutex_);
  
  auto it = terminals_.find(terminalId);
  if (it != terminals_.end()) {
    GeoGrid grid = locationToGrid(it->second.location);
    removeTerminalFromGrid(terminalId, grid);
    terminals_.erase(it);
    
    LOG_DEBUG << "Terminal " << terminalId << " unregistered";
  }
}

void GeoRouter::updateTerminalLocation(const std::string& terminalId,
                                       const Location& location) {
  std::lock_guard<std::mutex> lock(mutex_);
  
  auto it = terminals_.find(terminalId);
  if (it != terminals_.end()) {
    // 从旧网格中移除
    GeoGrid oldGrid = locationToGrid(it->second.location);
    removeTerminalFromGrid(terminalId, oldGrid);
    
    // 更新位置
    it->second.location = location;
    
    // 添加到新网格
    GeoGrid newGrid = locationToGrid(location);
    addTerminalToGrid(terminalId, newGrid);
    
    LOG_DEBUG << "Terminal " << terminalId << " moved from grid (" 
              << oldGrid.gridX << ", " << oldGrid.gridY << ") to (" 
              << newGrid.gridX << ", " << newGrid.gridY << ")";
  }
}

void GeoRouter::updateTerminalStatus(const std::string& terminalId,
                                     bool isConnected) {
  std::lock_guard<std::mutex> lock(mutex_);
  
  auto it = terminals_.find(terminalId);
  if (it != terminals_.end()) {
    it->second.isConnected = isConnected;
    
    if (isConnected) {
      LOG_DEBUG << "Terminal " << terminalId << " connected";
      deliverCachedMessages(terminalId);
    } else {
      LOG_DEBUG << "Terminal " << terminalId << " disconnected";
    }
  }
}

void GeoRouter::routeMessage(const std::string& targetId,
                             const std::string& message,
                             MessagePriority priority) {
  Timestamp startTime = Timestamp::now();
  
  std::lock_guard<std::mutex> lock(mutex_);
  stats_.totalRoutes++;
  
  auto it = terminals_.find(targetId);
  if (it != terminals_.end()) {
    if (it->second.isConnected) {
      if (sendCallback_) {
        sendCallback_(targetId, message);
        stats_.directRoutes++;
        LOG_DEBUG << "Message routed directly to " << targetId;
      }
    } else {
      cacheOfflineMessage(targetId, message, priority);
      LOG_DEBUG << "Message cached for offline terminal " << targetId;
    }
  } else {
    LOG_WARN << "Unknown target terminal: " << targetId;
  }
  
  // 更新统计信息
  Timestamp endTime = Timestamp::now();
  int64_t duration = endTime.microSecondsSinceEpoch() - startTime.microSecondsSinceEpoch();
  stats_.avgRoutingTime = (stats_.avgRoutingTime * (stats_.totalRoutes - 1) + duration) / stats_.totalRoutes;
}

void GeoRouter::broadcastToArea(const Location& center,
                                double radius,
                                const std::string& message,
                                TerminalType targetType,
                                MessagePriority priority) {
  Timestamp startTime = Timestamp::now();
  
  std::lock_guard<std::mutex> lock(mutex_);
  stats_.totalRoutes++;
  stats_.broadcastRoutes++;
  
  // 计算需要覆盖的网格范围
  GeoGrid centerGrid = locationToGrid(center);
  
  // 计算网格覆盖范围
  double metersPerLat = metersPerDegreeLatitude(center.latitude);
  double metersPerLon = metersPerDegreeLongitude(center.latitude);
  int gridLatRadius = static_cast<int>(ceil(radius / metersPerLat / gridSize_));
  int gridLonRadius = static_cast<int>(ceil(radius / metersPerLon / gridSize_));
  
  int count = 0;
  
  // 遍历所有可能的网格
  for (int x = -gridLonRadius; x <= gridLonRadius; ++x) {
    for (int y = -gridLatRadius; y <= gridLatRadius; ++y) {
      GeoGrid grid;
      grid.gridX = centerGrid.gridX + x;
      grid.gridY = centerGrid.gridY + y;
      
      auto gridIt = gridMap_.find(grid);
      if (gridIt != gridMap_.end()) {
        // 检查网格内的每个终端
        for (const std::string& terminalId : gridIt->second) {
          auto terminalIt = terminals_.find(terminalId);
          if (terminalIt != terminals_) {
            const TerminalInfo& info = terminalIt->second;
            if (info.type == targetType && info.isConnected) {
              // 精确检查是否在半径范围内
              if (calculateDistance(center, info.location) <= radius) {
                if (sendCallback_) {
                  sendCallback_(terminalId, message);
                  count++;
                }
              }
            }
          }
        }
      }
    }
  }
  
  LOG_INFO << "Broadcast message to " << count << " terminals in area (" 
           << center.latitude << ", " << center.longitude ") radius " << radius << "m";
  
  // 更新统计信息
  Timestamp endTime = Timestamp::now();
  int64_t duration = endTime.microSecondsSinceEpoch() - startTime.microSecondsSinceEpoch();
  stats_.avgRoutingTime = (stats_.avgRoutingTime * (stats_.totalRoutes - 1) + duration) / stats_.totalRoutes;
}

void GeoRouter::broadcastToAll(const std::string& message,
                               TerminalType targetType,
                               MessagePriority priority) {
  Timestamp startTime = Timestamp::now();
  
  std::lock_guard<std::mutex> lock(mutex_);
  stats_.totalRoutes++;
  stats_.broadcastRoutes++;
  
  int count = 0;
  
  for (const auto& pair : terminals_) {
    const TerminalInfo& info = pair.second;
    if (info.type == targetType && info.isConnected) {
      if (sendCallback_) {
        sendCallback_(pair.first, message);
        count++;
      }
    }
  }
  
  LOG_INFO << "Broadcast message to " << count << " terminals of type " 
           << static_cast<int>(targetType);
  
  // 更新统计信息
  Timestamp endTime = Timestamp::now();
  int64_t duration = endTime.microSecondsSinceEpoch() - startTime.microSecondsSinceEpoch();
  stats_.avgRoutingTime = (stats_.avgRoutingTime * (stats_.totalRoutes - 1) + duration) / stats_.totalRoutes;
}

std::vector<std::string> GeoRouter::getNearbyTerminals(const Location& center,
                                                       double radius,
                                                       TerminalType type,
                                                       bool onlyConnected) const {
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<std::string> result;
  
  // 计算需要覆盖的网格范围
  GeoGrid centerGrid = locationToGrid(center);
  
  double metersPerLat = metersPerDegreeLatitude(center.latitude);
  double metersPerLon = metersPerDegreeLongitude(center.latitude);
  int gridLatRadius = static_cast<int>(ceil(radius / metersPerLat / gridSize_));
  int gridLonRadius = static_cast<int>(ceil(radius / metersPerLon / gridSize_));
  
  // 遍历所有可能的网格
  for (int x = -gridLonRadius; x <= gridLonRadius; ++x) {
    for (int y = -gridLatRadius; y <= gridLatRadius; ++y) {
      GeoGrid grid;
      grid.gridX = centerGrid.gridX + x;
      grid.gridY = centerGrid.gridY + y;
      
      auto gridIt = gridMap_.find(grid);
      if (gridIt != gridMap_.end()) {
        // 检查网格内的每个终端
        for (const std::string& terminalId : gridIt->second) {
          auto terminalIt = terminals_.find(terminalId);
          if (terminalIt != terminals_) {
            const TerminalInfo& info = terminalIt->second;
            if (info.type == type && (!onlyConnected || info.isConnected)) {
              if (calculateDistance(center, info.location) <= radius) {
                result.push_back(terminalId);
              }
            }
          }
        }
      }
    }
  }
  
  return result;
}

bool GeoRouter::getTerminalInfo(const std::string& terminalId,
                                 TerminalInfo& info) const {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = terminals_.find(terminalId);
  if (it != terminals_.end()) {
    info = it->second;
    return true;
  }
  return false;
}

double GeoRouter::calculateDistance(const Location& loc1, const Location& loc2) {
  double lat1 = toRadians(loc1.latitude);
  double lon1 = toRadians(loc1.longitude);
  double lat2 = toRadians(loc2.latitude);
  double lon2 = toRadians(loc2.longitude);
  
  double dLat = lat2 - lat1;
  double dLon = lon2 - lon1;
  
  // Haversine公式
  double a = sin(dLat / 2) * sin(dLat / 2) +
             cos(lat1) * cos(lat2) *
             sin(dLon / 2) * sin(dLon / 2);
  double c = 2 * atan2(sqrt(a), sqrt(1 - a));
  
  return earthRadius_ * c;
}

GeoGrid GeoRouter::locationToGrid(const Location& loc) const {
  // 计算赤道处的每度距离
  double metersPerLat = metersPerDegreeLatitude(0.0);
  double metersPerLon = metersPerDegreeLongitude(0.0);
  
  // 计算相对于本初子午线和赤道的偏移
  double latOffset = loc.latitude * metersPerLat;
  double lonOffset = loc.longitude * metersPerLon;
  
  GeoGrid grid;
  grid.gridX = static_cast<int32_t>(floor(lonOffset / gridSize_));
  grid.gridY = static_cast<int32_t>(floor(latOffset / gridSize_));
  
  return grid;
}

std::vector<std::string> GeoRouter::getTerminalsInGrid(const GeoGrid& grid) const {
  std::lock_guard<std::mutex> lock(mutex_);
  
  auto it = gridMap_.find(grid);
  if (it != gridMap_.end()) {
    return it->second;
  }
  
  return std::vector<std::string>();
}

void GeoRouter::cleanupOfflineTerminals(Timestamp maxOfflineTime) {
  std::lock_guard<std::mutex> lock(mutex_);
  
  for (auto it = terminals_.begin(); it != terminals_.end(); ) {
    if (!it->second.isConnected && 
        it->second.location.timestamp < maxOfflineTime) {
      LOG_DEBUG << "Cleaning up offline terminal: " << it->first;
      
      GeoGrid grid = locationToGrid(it->second.location);
      removeTerminalFromGrid(it->first, grid);
      it = terminals_.erase(it);
    } else {
      ++it;
    }
  }
  
  // 清理空网格
  for (auto it = gridMap_.begin(); it != gridMap_.end(); ) {
    if (it->second.empty()) {
      it = gridMap_.erase(it);
    } else {
      ++it;
    }
  }
}

GeoRouter::Statistics GeoRouter::getStatistics() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return stats_;
}

GeoGrid GeoRouter::findTerminalGrid(const std::string& terminalId) const {
  auto it = terminals_.find(terminalId);
  if (it != terminals_.end()) {
    return locationToGrid(it->second.location);
  }
  return {0, 0};
}

void GeoRouter::removeTerminalFromGrid(const std::string& terminalId, const GeoGrid& grid) {
  auto it = gridMap_.find(grid);
  if (it != gridMap_.end()) {
    auto& terminals = it->second;
    auto termIt = std::find(terminals.begin(), terminals.end(), terminalId);
    if (termIt != terminals.end()) {
      terminals.erase(termIt);
    }
  }
}

void GeoRouter::addTerminalToGrid(const std::string& terminalId, const GeoGrid& grid) {
  auto& terminals = gridMap_[grid];
  auto it = std::find(terminals.begin(), terminals.end(), terminalId);
  if (it == terminals.end()) {
    terminals.push_back(terminalId);
  }
}

bool GeoRouter::isTerminalInArea(const TerminalInfo& terminal,
                                 const Location& center,
                                 double radius) const {
  return calculateDistance(terminal.location, center) <= radius;
}

void GeoRouter::cacheOfflineMessage(const std::string& terminalId,
                                    const std::string& message,
                                    MessagePriority priority) {
  CachedMessage cached;
  cached.message = message;
  cached.priority = priority;
  cached.timestamp = Timestamp::now();
  
  offlineMessages_[terminalId].push_back(cached);
  stats_.cachedMessages++;
  
  // 限制每个终端的离线消息数量（最多1000条）
  auto& messages = offlineMessages_[terminalId];
  if (messages.size() > 1000) {
    messages.erase(messages.begin());
  }
}

void GeoRouter::deliverCachedMessages(const std::string& terminalId) {
  auto it = offlineMessages_.find(terminalId);
  if (it != offlineMessages_.end()) {
    // 按优先级排序
    auto& messages = it->second;
    std::sort(messages.begin(), messages.end(),
              [](const CachedMessage& a, const CachedMessage& b) {
                return a.priority > b.priority;
              });
    
    // 发送所有缓存消息
    for (const CachedMessage& msg : messages) {
      if (sendCallback_) {
        sendCallback_(terminalId, msg.message);
        stats_.deliveredFromCache++;
      }
    }
    
    LOG_INFO << "Delivered " << messages.size() << " cached messages to terminal " << terminalId;
    offlineMessages_.erase(it);
  }
}

} // namespace iot
