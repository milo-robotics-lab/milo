#include "IsaacDrive.h"
#include <sstream>

namespace milo {

IsaacDrive::IsaacDrive(uint16_t feedbackPort, uint16_t targetPort)
    : Node("milo_isaac_drive"), targetPort_(targetPort),
      socket_(feedbackPort, [this](auto packet) { receive(packet); }) {
    clock_ = create_publisher<rosgraph_msgs::msg::Clock>("/clock", rclcpp::ClockQoS());
}

void IsaacDrive::stop() {
    socket_.send(targetPort_, "MW2 0 0 0 0 0");
}

void IsaacDrive::receive(std::string_view packet) {
    std::istringstream in{std::string(packet)};
    std::string tag, extra;
    Sample next;
    if (!(in >> tag >> next.session >> next.sequence >> next.seconds >> next.left >> next.right)
        || tag != "ME1" || in >> extra || next.session <= 0 || next.sequence <= 0 ||
        next.seconds < 0 || next.seconds >= 2147483647 || !std::isfinite(next.seconds) ||
        !std::isfinite(next.left) || !std::isfinite(next.right)) return;
    std::lock_guard<std::mutex> guard(mutex_);
    if (next.session < latest_.session || (next.session == latest_.session &&
        (next.sequence <= latest_.sequence || next.seconds <= latest_.seconds))) return;
    latest_ = next;
}

IsaacDrive::Status IsaacDrive::poll(int64_t clockNs, Sample& sample) {
    Sample latest;
    {
        std::lock_guard<std::mutex> guard(mutex_);
        latest = latest_;
    }
    if (!latest.session) return Status::Waiting;
    if (latest.session != origin_.session) {
        const bool restart = origin_.session != 0;
        origin_ = latest;
        pending_ = {};
        processed_ = 0;
        if (restart) {
            stop();
            return Status::Reset;
        }
    }

    // Wait until the consumer's ROS clock matches the encoder sample.
    auto status = Status::Waiting;
    if (pending_.sequence) {
        if (clockNs == std::llround(pending_.seconds * 1e9)) {
            sample = pending_;
            sample.left -= origin_.left;
            sample.right -= origin_.right;
            processed_ = sample.sequence;
            status = Status::Ready;
        } else if (std::chrono::steady_clock::now() - sent_ < std::chrono::milliseconds(100)) {
            return Status::Waiting;
        }
        pending_ = {};
    }
    if (latest.sequence != processed_ && latest.seconds > 0) {
        pending_ = latest;
        sent_ = std::chrono::steady_clock::now();
        rosgraph_msgs::msg::Clock tick;
        tick.clock = rclcpp::Time(std::llround(latest.seconds * 1e9), RCL_ROS_TIME);
        clock_->publish(tick);
    }
    return status;
}

void IsaacDrive::send(const Sample& sample, uint64_t inputId, const std::array<double, 2>& speeds) {
    if (!inputId || !std::isfinite(speeds[0]) || !std::isfinite(speeds[1])) {
        stop();
        return;
    }
    // Isaac accepts degrees/s and verifies the echoed encoder sample and input order.
    const double degrees = 180.0 / std::acos(-1.0);
    std::ostringstream out;
    out << "MW2 " << sample.session << ' ' << sample.sequence << ' ' << inputId
        << ' ' << speeds[0] * degrees << ' ' << speeds[1] * degrees;
    socket_.send(targetPort_, out.str());
}
} // namespace milo
