#pragma once

#include "DriveCommand.h"

namespace milo {

struct WheelCommand {
    double left_rpm;
    double right_rpm;
    DriveClock::time_point expires;
    std::uint64_t input_id;
};

inline constexpr Topic<WheelCommand> wheel_commands{"wheel/command"};

} // namespace milo
