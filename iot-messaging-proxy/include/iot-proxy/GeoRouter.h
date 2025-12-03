#ifndef GEO_ROUTER_H
#define GEO_ROUTER_H

#include "muduo/base/noncopyable.h"
#include "muduo/base/Timestamp.h"
#include <string>
#include <map>
#include <vector>
#include <mutex>
#include <memory>

namespace iot {

struct Location {
  double latitude;
  double longitude;
  double altitude;
  muduo::Timestamp timestamp;
};

struct TerminalInfo {
  std::string terminalId;
  TerminalType type;
  Location location;
  bool isConnected;
};

// 地理区域划分（网格）
struct GeoGrid {
  int32_t gridX;
  int32_t gridY;
  
  bool operator==(const GeoGrid& other) const {
    return gridX == other.gridX && gridY == other.gridY;
  }
};

// 哈希函数支持
namespace std {
  template<> struct hash<GeoGrid> {
    size_t operator()(const GeoGrid& grid) const {
      return (static_cast<size_t>(grid.gridX) << 32) | static_cast<uint32_t>(grid.gridY);
    }
  };
}

// 基于地理位置的智能路由器
class GeoRouter : public muduo::noncopyable {
public:
  typedef std::shared_ptr<GeoRouter> Ptr;
  typedef std::function<void(const std::string& targetId, const std::string& message)> SendCallback;
  
  // 构造函数
  // gridSize: 网格大小（单位：米）
  explicit GeoRouter(double gridSize = 1000.0);
  
  ~GeoRouter();
  
  // 设置发送回调
  void setSendCallback(const SendCallback& cb) {
    sendCallback_ = cb;
  }
  
  // 注册终端
  void registerTerminal(const std::string& terminalId,
                        TerminalType type,
                        const Location& location,
                        bool isConnected = true);
  
  // 注销终端
  void unregisterTerminal(const std::string& terminalId);
  
  // 更新终端位置
  void updateTerminalLocation(const std::string& terminalId,
                              const Location& location);
  
  // 更新终端连接状态
  void updateTerminalStatus(const std::string& terminalId,
                            bool isConnected);
  
  // 路由消息到目标终端
  // 如果目标在线，直接发送；如果离线，存储到本地缓存
  void routeMessage(const std::string& targetId,
                    const std::string& message,
                    MessagePriority priority = MessagePriority::LOW);
  
  // 广播消息到指定区域内的所有终端
  void broadcastToArea(const Location& center,
                       double radius,
                       const std::string& message,
                       TerminalType targetType = TerminalType::VEHICLE,
                       MessagePriority priority = MessagePriority::LOW);
  
  // 广播消息到所有终端
  void broadcastToAll(const std::string& message,
                      TerminalType targetType = TerminalType::VEHICLE,
                      MessagePriority priority = MessagePriority::LOW);
  
  // 获取附近的终端
  std::vector<std::string> getNearbyTerminals(const Location& center,
                                               double radius,
                                               TerminalType type = TerminalType::VEHICLE,
                                               bool onlyConnected = true) const;
  
  // 获取指定终端的信息
  bool getTerminalInfo(const std::string& terminalId,
                       TerminalInfo& info) const;
  
  // 计算两个位置之间的距离（米）
  static double calculateDistance(const Location& loc1, const Location& loc2);
  
  // 经纬度转换为网格坐标
  GeoGrid locationToGrid(const Location& loc) const;
  
  // 获取网格内的所有终端
  std::vector<std::string> getTerminalsInGrid(const GeoGrid& grid) const;
  
  // 清理离线终端缓存（应定期调用）
  void cleanupOfflineTerminals(muduo::Timestamp maxOfflineTime);
  
  // 统计信息
  struct Statistics {
    uint64_t totalRoutes = 0;
    uint64_t directRoutes = 0;
    uint64_t broadcastRoutes = 0;
    uint64_t cachedMessages = 0;
    uint64_t deliveredFromCache = 0;
    double avgRoutingTime = 0.0;
  };
  
  Statistics getStatistics() const;
  
private:
  // 网格到终端的映射
  typedef std::unordered_map<GeoGrid, std::vector<std::string>> GridMap;
  
  // 查找终端所在的网格
  GeoGrid findTerminalGrid(const std::string& terminalId) const;
  
  // 从网格中移除终端
  void removeTerminalFromGrid(const std::string& terminalId, const GeoGrid& grid);
  
  // 添加终端到网格
  void addTerminalToGrid(const std::string& terminalId, const GeoGrid& grid);
  
  // 检查终端是否在指定区域内
  bool isTerminalInArea(const TerminalInfo& terminal,
                        const Location& center,
                        double radius) const;
  
  // 存储离线消息
  void cacheOfflineMessage(const std::string& terminalId,
                           const std::string& message,
                           MessagePriority priority);
  
  // 补发离线消息
  void deliverCachedMessages(const std::string& terminalId);
  
  const double gridSize_; // 网格大小（米）
  const double earthRadius_; // 地球半径（米）
  
  mutable std::mutex mutex_;
  std::map<std::string, TerminalInfo> terminals_; // 终端ID到信息的映射
  GridMap gridMap_; // 网格到终端列表的映射
  
  // 离线消息缓存
  struct CachedMessage {
    std::string message;
    MessagePriority priority;
    muduo::Timestamp timestamp;
  };
  
  std::map<std::string, std::vector<CachedMessage>> offlineMessages_;
  
  SendCallback sendCallback_;
  Statistics stats_;
};

} // namespace iot

#endif // GEO_ROUTER_H
