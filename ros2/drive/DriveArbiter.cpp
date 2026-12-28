#include "DriveArbiter.h"
#include "common/RobotConstants.h"
#include <algorithm>
#include <cmath>

namespace milo {

bool DriveArbiter::requestNavigation(DriveClock::time_point now) {
    if (!idle_ || now - idle_->issued >= timeout) return false;
    if (latest_ && latest_->source == DriveSource::Manual && latest_->issued >= idle_->issued)
        return false;
    latest_.reset();
    autonomous_ = true;
    return true;
}

void DriveArbiter::revokeNavigation() {
    if (autonomous_) latest_.reset();
    autonomous_ = false;
}

void DriveArbiter::accept(DriveCommand command, DriveClock::time_point now) {
    if (command.issued > now || now - command.issued >= timeout) return;
    if (command.idle) {
        if (command.source == DriveSource::Manual && (!idle_ || command.issued > idle_->issued)) {
            command.forward_mps = command.yaw_rad_s = 0;
            idle_ = command;
        }
        return;
    }
    if (command.source == DriveSource::Autonomous && !autonomous_) return;
    // Manual takeover (including a stop) lasts until an explicit new session.
    // A later autonomy callback must never undo it.
    if (command.source == DriveSource::Manual) revokeNavigation();
    if (latest_ && command.source == latest_->source && command.issued <= latest_->issued) return;
    if (!std::isfinite(command.forward_mps) || !std::isfinite(command.yaw_rad_s)) {
        command.forward_mps = command.yaw_rad_s = 0;
    }
    command.forward_mps = std::clamp(command.forward_mps,
                                     -constants::drive::maxForwardMps, constants::drive::maxForwardMps);
    command.yaw_rad_s = std::clamp(command.yaw_rad_s,
                                   -constants::drive::maxYawRadS, constants::drive::maxYawRadS);
    latest_ = command;
}

DriveCommand DriveArbiter::select(DriveClock::time_point now) const {
    const bool idle = idle_ && now - idle_->issued < timeout;
    if (latest_ && now >= latest_->issued && now - latest_->issued < timeout) {
        if (latest_->source == DriveSource::Manual) {
            if (!idle || latest_->issued >= idle_->issued) return *latest_;
        } else if (autonomous_ && (!idle_ || idle)) return *latest_;
    }
    if (idle) return *idle_;
    return {DriveSource::Manual, now, 0, 0};
}

} // namespace milo
