// Copyright 2023, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include "UserGroup.h"

namespace gateway
{

void UserGroup::addUserToGroup(int64_t userId, int64_t groupId)
{
    MutexLockGuard lock(mutex_);

    // 将用户添加到组
    groupMap_[groupId].insert(userId);

    // 将组添加到用户的组列表
    userGroupMap_[userId].insert(groupId);
}

void UserGroup::removeUserFromGroup(int64_t userId, int64_t groupId)
{
    MutexLockGuard lock(mutex_);

    // 从组中移除用户
    auto groupIt = groupMap_.find(groupId);
    if (groupIt != groupMap_.end())
    {
        groupIt->second.erase(userId);
        if (groupIt->second.empty())
        {
            groupMap_.erase(groupIt);
        }
    }

    // 从用户的组列表中移除组
    auto userIt = userGroupMap_.find(userId);
    if (userIt != userGroupMap_.end())
    {
        userIt->second.erase(groupId);
        if (userIt->second.empty())
        {
            userGroupMap_.erase(userIt);
        }
    }
}

void UserGroup::removeUserFromAllGroups(int64_t userId)
{
    MutexLockGuard lock(mutex_);

    // 获取用户所属的所有组
    auto userIt = userGroupMap_.find(userId);
    if (userIt == userGroupMap_.end())
    {
        return;
    }

    // 从每个组中移除用户
    const std::unordered_set<int64_t>& groups = userIt->second;
    for (int64_t groupId : groups)
    {
        auto groupIt = groupMap_.find(groupId);
        if (groupIt != groupMap_.end())
        {
            groupIt->second.erase(userId);
            if (groupIt->second.empty())
            {
                groupMap_.erase(groupIt);
            }
        }
    }

    // 从用户组映射中移除用户
    userGroupMap_.erase(userIt);
}

UserGroup::UserIdSet UserGroup::getGroupMembers(int64_t groupId) const
{
    MutexLockGuard lock(mutex_);

    auto it = groupMap_.find(groupId);
    if (it != groupMap_.end())
    {
        return it->second;
    }

    return UserIdSet();
}

std::unordered_set<int64_t> UserGroup::getUserGroups(int64_t userId) const
{
    MutexLockGuard lock(mutex_);

    auto it = userGroupMap_.find(userId);
    if (it != userGroupMap_.end())
    {
        return it->second;
    }

    return std::unordered_set<int64_t>();
}

bool UserGroup::isUserInGroup(int64_t userId, int64_t groupId) const
{
    MutexLockGuard lock(mutex_);

    auto groupIt = groupMap_.find(groupId);
    if (groupIt != groupMap_.end())
    {
        return groupIt->second.count(userId) > 0;
    }

    return false;
}

size_t UserGroup::getGroupCount() const
{
    MutexLockGuard lock(mutex_);
    return groupMap_.size();
}

size_t UserGroup::getUserCount() const
{
    MutexLockGuard lock(mutex_);
    return userGroupMap_.size();
}

} // namespace gateway
