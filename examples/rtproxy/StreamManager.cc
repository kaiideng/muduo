#include "examples/rtproxy/StreamManager.h"
#include "muduo/base/Logging.h"
#include <algorithm>

using namespace muduo;
using namespace muduo::net;

StreamManager::StreamManager(size_t maxCacheSize)
  : maxCacheSize_(maxCacheSize) {
}

StreamManager::~StreamManager() {
}

void StreamManager::addPacket(const std::string& streamId, const StreamPacketPtr& packet) {
  MutexLockGuard lock(mutex_);
  StreamInfo& streamInfo = streams_[streamId];
  
  // 如果包已经存在，忽略
  if (streamInfo.packets.find(packet->sequenceNumber) != streamInfo.packets.end()) {
    return;
  }
  
  // 添加包到缓存
  streamInfo.packets[packet->sequenceNumber] = packet;
  streamInfo.sequenceNumbers.push_back(packet->sequenceNumber);
  streamInfo.totalPackets++;
  streamInfo.lastPacketTimestamp = packet->timestamp;
  
  // 检查是否有丢包
  if (packet->sequenceNumber > streamInfo.nextExpectedSequenceNumber) {
    uint32_t missing = packet->sequenceNumber - streamInfo.nextExpectedSequenceNumber;
    streamInfo.missingPackets += missing;
    LOG_WARN << "Missing " << missing << " packets in stream " << streamId 
             << ", expected " << streamInfo.nextExpectedSequenceNumber 
             << ", got " << packet->sequenceNumber;
  }
  
  // 更新下一个期望的序列号
  if (packet->sequenceNumber >= streamInfo.nextExpectedSequenceNumber) {
    streamInfo.nextExpectedSequenceNumber = packet->sequenceNumber + 1;
  }
  
  // 清理过期的包
  cleanupExpiredPackets(streamId);
}

StreamPacketPtr StreamManager::getPacket(const std::string& streamId, uint32_t sequenceNumber) {
  MutexLockGuard lock(mutex_);
  auto streamIt = streams_.find(streamId);
  if (streamIt == streams_.end()) {
    return StreamPacketPtr();
  }
  
  auto packetIt = streamIt->second.packets.find(sequenceNumber);
  if (packetIt == streamIt->second.packets.end()) {
    return StreamPacketPtr();
  }
  
  // 标记为已重传
  streamIt->second.retransmittedPackets++;
  return packetIt->second;
}

std::deque<StreamPacketPtr> StreamManager::getPacketsFrom(const std::string& streamId, uint32_t startSequenceNumber, size_t maxCount) {
  std::deque<StreamPacketPtr> packets;
  MutexLockGuard lock(mutex_);
  
  auto streamIt = streams_.find(streamId);
  if (streamIt == streams_.end()) {
    return packets;
  }
  
  StreamInfo& streamInfo = streamIt->second;
  
  // 从startSequenceNumber开始查找连续的包
  for (uint32_t i = 0; i < maxCount; ++i) {
    uint32_t sequenceNumber = startSequenceNumber + i;
    auto packetIt = streamInfo.packets.find(sequenceNumber);
    if (packetIt == streamInfo.packets.end()) {
      break; // 遇到缺失的包，停止查找
    }
    
    packets.push_back(packetIt->second);
    streamInfo.retransmittedPackets++;
  }
  
  return packets;
}

bool StreamManager::hasMissingPackets(const std::string& streamId, uint32_t expectedSequenceNumber) {
  MutexLockGuard lock(mutex_);
  auto streamIt = streams_.find(streamId);
  if (streamIt == streams_.end()) {
    return false;
  }
  
  return expectedSequenceNumber < streamIt->second.nextExpectedSequenceNumber;
}

uint32_t StreamManager::getNextExpectedSequenceNumber(const std::string& streamId) {
  MutexLockGuard lock(mutex_);
  auto streamIt = streams_.find(streamId);
  if (streamIt == streams_.end()) {
    return 0;
  }
  
  return streamIt->second.nextExpectedSequenceNumber;
}

void StreamManager::setNextExpectedSequenceNumber(const std::string& streamId, uint32_t sequenceNumber) {
  MutexLockGuard lock(mutex_);
  StreamInfo& streamInfo = streams_[streamId];
  streamInfo.nextExpectedSequenceNumber = sequenceNumber;
}

void StreamManager::cleanupExpiredPackets(const std::string& streamId) {
  MutexLockGuard lock(mutex_);
  auto streamIt = streams_.find(streamId);
  if (streamIt == streams_.end()) {
    return;
  }
  
  StreamInfo& streamInfo = streamIt->second;
  
  // 如果缓存的包数量超过maxCacheSize，删除最旧的包
  while (streamInfo.sequenceNumbers.size() > maxCacheSize_) {
    uint32_t oldestSequenceNumber = streamInfo.sequenceNumbers.front();
    streamInfo.sequenceNumbers.pop_front();
    streamInfo.packets.erase(oldestSequenceNumber);
  }
}

void StreamManager::cleanupAllExpiredPackets() {
  MutexLockGuard lock(mutex_);
  for (auto& stream : streams_) {
    cleanupExpiredPackets(stream.first);
  }
}

StreamManager::StreamStats StreamManager::getStreamStats(const std::string& streamId) {
  StreamStats stats = {0, 0, 0, 0};
  MutexLockGuard lock(mutex_);
  
  auto streamIt = streams_.find(streamId);
  if (streamIt == streams_.end()) {
    return stats;
  }
  
  const StreamInfo& streamInfo = streamIt->second;
  stats.totalPackets = streamInfo.totalPackets;
  stats.missingPackets = streamInfo.missingPackets;
  stats.retransmittedPackets = streamInfo.retransmittedPackets;
  stats.lastPacketTimestamp = streamInfo.lastPacketTimestamp;
  
  return stats;
}
