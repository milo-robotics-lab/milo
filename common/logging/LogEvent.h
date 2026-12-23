#pragma once

#include <string>
#include "core_systems/Topic.h"

namespace milo {

struct LogEvent {
    std::string source;
    std::string message;
};

inline constexpr Topic<LogEvent> LogTopic{
    "system.errors"
};

}