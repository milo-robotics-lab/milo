#pragma once

#include "WheelCommand.h"
#include "WheelGeometry.h"

namespace milo {

class WheelSpeedCalculator {
public:
    explicit WheelSpeedCalculator(WheelGeometry geometry) : geometry_(geometry) { geometry.validate(); }
    WheelCommand calculate(const DriveCommand& command, DriveClock::time_point expires) const;

private:
    WheelGeometry geometry_;
};

} // namespace milo
