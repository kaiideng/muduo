// Copyright 2023, Your Name.  All rights reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the License file.

#include "ServiceNode.h"

namespace service_registry
{

const muduo::string NodeStatusToString(NodeStatus status)
{
    switch (status)
    {
    case NodeStatus::kUnknown:
        return "Unknown";
    case NodeStatus::kOnline:
        return "Online";
    case NodeStatus::kOffline:
        return "Offline";
    case NodeStatus::kUnhealthy:
        return "Unhealthy";
    default:
        return "Invalid";
    }
}

} // namespace service_registry
