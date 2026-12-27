#pragma once

#include "Topic.h"
#include <array>
#include <cstdint>

namespace milo {

struct ImuData {
    static constexpr const char* frame_id = "imu_link";
    std::uint64_t session, sequence;
    double simulation_s;
    std::array<double, 3> acceleration_mps2; // XYZ, includes gravity
    std::array<double, 3> angular_velocity_rad_s;
    std::array<double, 4> orientation_xyzw;
};

inline constexpr Topic<ImuData> imu_data{"imu/data"};

} // namespace milo
