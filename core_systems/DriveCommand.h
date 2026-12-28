#pragma once

#include "Topic.h"
#include <chrono>
#include <cstdint>

namespace milo {

using DriveClock = std::chrono::steady_clock;
enum class DriveSource { Manual, Autonomous };

struct DriveCommand {
    DriveSource source;
    DriveClock::time_point issued;
    double forward_mps;
    double yaw_rad_s;
    // Increasing command sequence within this session. Zero denotes a watchdog stop.
    std::uint64_t input_id = 0;
    bool idle = false; // Viewer heartbeat, not a request for control.
};

inline constexpr Topic<DriveCommand> manual_drive{"drive/manual"};
inline constexpr Topic<DriveCommand> autonomous_drive{"drive/autonomous"};

} // namespace milo
