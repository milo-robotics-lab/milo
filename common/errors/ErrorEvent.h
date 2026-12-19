#pragma once

#include <string>
#include "core_systems/Topic.h"

namespace milo {

struct ErrorEvent {
    std::string source;
    std::string message;
};

inline constexpr Topic<ErrorEvent> ErrorTopic{
    "system.errors"
};

}