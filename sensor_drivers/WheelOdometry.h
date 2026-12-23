#pragma once

#include "Topic.h"
#include <cstdint>

namespace milo {

struct WheelOdometry {
    std::uint64_t session;
    std::uint64_t sequence;
    double simulation_s;
    double x_m, y_m, yaw_rad;
    double forward_mps, yaw_rad_s;
};

inline constexpr Topic<WheelOdometry> wheel_odometry{"wheel/odometry"};

} // namespace milo
