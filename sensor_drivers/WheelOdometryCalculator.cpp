#include "WheelOdometryCalculator.h"

namespace milo {

std::optional<WheelOdometry> WheelOdometryCalculator::update(std::uint64_t session,
    std::uint64_t sequence, double seconds, double left, double right) {
    if (!std::isfinite(seconds) || seconds < 0 || !std::isfinite(left) || !std::isfinite(right))
        return std::nullopt;
    WheelOdometry next{session, sequence, seconds, 0, 0, 0, 0, 0};
    if (pose_ && session < pose_->session) return std::nullopt;
    if (pose_ && session == pose_->session) {
        const double dt = seconds - pose_->simulation_s;
        if (sequence <= pose_->sequence || dt <= 0) return std::nullopt;
        const double dl = (left - left_) * geometry_.radius_m;
        const double dr = (right - right_) * geometry_.radius_m;
        const double distance = (dl + dr) / 2;
        const double turn = (dr - dl) / geometry_.track_m;
        // Exact constant-curvature arc, expressed as the chord at the midpoint heading.
        const double half = turn / 2;
        const double chord = distance * (half == 0 ? 1 : std::sin(half) / half);
        next.x_m = pose_->x_m + chord * std::cos(pose_->yaw_rad + half);
        next.y_m = pose_->y_m + chord * std::sin(pose_->yaw_rad + half);
        next.yaw_rad = pose_->yaw_rad + turn;
        next.forward_mps = distance / dt;
        next.yaw_rad_s = turn / dt;
        if (!std::isfinite(next.x_m) || !std::isfinite(next.y_m) || !std::isfinite(next.yaw_rad) ||
            !std::isfinite(next.forward_mps) || !std::isfinite(next.yaw_rad_s)) return std::nullopt;
    }
    left_ = left;
    right_ = right;
    pose_ = next;
    return pose_;
}

} // namespace milo
