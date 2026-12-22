#include "WheelSpeedCalculator.h"

namespace milo {

WheelCommand WheelSpeedCalculator::calculate(const DriveCommand& command, DriveClock::time_point expires) const {
    const double offset = command.yaw_rad_s * geometry_.track_m / 2;
    const double rpm = 30 / (std::acos(-1.0) * geometry_.radius_m);
    return {(command.forward_mps - offset) * rpm, (command.forward_mps + offset) * rpm,
            expires, command.input_id};
}

} // namespace milo
