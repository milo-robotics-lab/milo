#pragma once

#include "Topic.h"
#include <cstdint>
#include <vector>

namespace milo {

struct LidarScan {
    static constexpr const char* frame_id = "lidar_link";
    std::uint64_t session, sequence;
    double simulation_s;
    double angle_min_rad, angle_increment_rad;
    double range_min_m, range_max_m;
    // Counterclockwise about +Z from angle_min. Infinity indicates no return.
    std::vector<float> ranges_m;
};

inline constexpr Topic<LidarScan> lidar_scan{"lidar/scan"};

} // namespace milo
