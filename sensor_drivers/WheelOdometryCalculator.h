#pragma once

#include "WheelOdometry.h"
#include "WheelGeometry.h"
#include <optional>

namespace milo {

class WheelOdometryCalculator {
public:
    explicit WheelOdometryCalculator(WheelGeometry geometry) : geometry_(geometry) { geometry.validate(); }

    // Cumulative measured joint angles. A newer session establishes a new origin.
    std::optional<WheelOdometry> update(std::uint64_t session, std::uint64_t sequence,
        double seconds, double left_rad, double right_rad);

private:
    WheelGeometry geometry_;
    std::optional<WheelOdometry> pose_;
    double left_ = 0, right_ = 0;
};

} // namespace milo
