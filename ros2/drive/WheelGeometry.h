#pragma once

#include <cmath>
#include <stdexcept>

namespace milo {

struct WheelGeometry {
    double radius_m;
    double track_m;

    void validate() const {
        if (!(radius_m > 0 && track_m > 0 && std::isfinite(radius_m) && std::isfinite(track_m)))
            throw std::invalid_argument("Expected positive finite wheel radius and track");
    }
};

} // namespace milo
