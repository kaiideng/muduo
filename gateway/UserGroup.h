// Copyright 2023, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#ifndef GATEWAY_USERGROUP_H
#define GATEWAY_USERGROUP_H

#include <muduo/base/Mutex.h>
#include <unordered_map>
#include <unordered_set>
#include <cstdint>

namespace gateway
{

class UserGroup : noncopyable
{
private:
    typedef std::unordered_set<int64_t> UserIdSet;
    typedef std::unordered_map<int64_t, UserIdSet> GroupMap;
    typedef std::unordered_map<int64_t, std::unordered_set<int64_t>> UserGroupMap;

public:
    UserGroup() = default;
    ~UserGroup() = default;

    // 添加用户到组
    void addUserToGroup(int64_t userId, int64_t groupId);

    // 从组中移除用户
    void removeUserFromGroup(int64_t userId, int64_t groupId);

    // 从所有组中移除用户
    void removeUserFromAllGroups(int64_t userId);

    // 获取组成员
    UserIdSet getGroupMembers(int64_t groupId) const;

    // 获取用户所属的所有组
    std::unordered_set<int64_t> getUserGroups(int64_t userId) const;

    // 检查用户是否在组中
    bool isUserInGroup(int64_t userId, int64_t groupId) const;

    // 获取组的数量
    size_t getGroupCount() const;

    // 获取用户的数量
    size_t getUserCount() const;

private:
    mutable MutexLock mutex_;
    GroupMap groupMap_ GUARDED_BY(mutex_);
    UserGroupMap userGroupMap_ GUARDED_BY(mutex_);
};

} // namespace gateway

#endif // GATEWAY_USERGROUP_H
