#ifndef MUDUO_EXAMPLES_RTPROXY_STREAMMANAGER_H
#define MUDUO_EXAMPLES_RTPROXY_STREAMMANAGER_H

#include "muduo/base/noncopyable.h"
#include "muduo/base/Mutex.h"
#include "muduo/net/Buffer.h"
#include <unordered_map>
#include <deque>
#include <string>
#include <memory>

namespace muduo {
namespace net {

struct StreamPacket {
  StreamPacket(uint32_t seq, const std::string& data, int64_t timestamp)
    : sequenceNumber(seq), payload(data), timestamp(timestamp) {} 
  
  uint32_t sequenceNumber;
  std::string payload;
  int64_t timestamp;
};

typedef std::shared_ptr<StreamPacket> StreamPacketPtr;

class StreamManager : noncopyable {
public:
  StreamManager(size_t maxCacheSize = 1000); // 默认缓存1000个包
  ~StreamManager();

  // 添加流包到缓存
  void addPacket(const std::string& streamId, const StreamPacketPtr& packet);
  
  // 获取指定序列号的包
  StreamPacketPtr getPacket(const std::string& streamId, uint32_t sequenceNumber);
  
  // 获取从指定序列号开始的多个包
  std::deque<StreamPacketPtr> getPacketsFrom(const std::string& streamId, uint32_t startSequenceNumber, size_t maxCount = 10);
  
  // 检查是否有丢包
  bool hasMissingPackets(const std::string& streamId, uint32_t expectedSequenceNumber);
  
  // 获取下一个期望的序列号
  uint32_t getNextExpectedSequenceNumber(const std::string& streamId);
  
  // 设置下一个期望的序列号
  void setNextExpectedSequenceNumber(const std::string& streamId, uint32_t sequenceNumber);
  
  // 清理过期的包（超过maxCacheSize的旧包）
  void cleanupExpiredPackets(const std::string& streamId);
  
  // 清理所有过期的包
  void cleanupAllExpiredPackets();
  
  // 获取流的统计信息
  struct StreamStats {
    uint32_t totalPackets;
    uint32_t missingPackets;
    uint32_t retransmittedPackets;
    int64_t lastPacketTimestamp;
  };
  
  StreamStats getStreamStats(const std::string& streamId);
  
private:
  struct StreamInfo {
    StreamInfo() 
      : nextExpectedSequenceNumber(0), 
        totalPackets(0), 
        missingPackets(0), 
        retransmittedPackets(0), 
        lastPacketTimestamp(0) {} 
    
    std::unordered_map<uint32_t, StreamPacketPtr> packets; // 序列号到包的映射
    std::deque<uint32_t> sequenceNumbers; // 包的序列号队列，用于维护顺序
    uint32_t nextExpectedSequenceNumber;
    uint32_t totalPackets;
    uint32_t missingPackets;
    uint32_t retransmittedPackets;
    int64_t lastPacketTimestamp;
  };
  
  typedef std::unordered_map<std::string, StreamInfo> StreamMap;
  
  size_t maxCacheSize_;
  MutexLock mutex_;
  StreamMap streams_ GUARDED_BY(mutex_);
};

} // namespace net
} // namespace muduo

#endif // MUDUO_EXAMPLES_RTPROXY_STREAMMANAGER_H
