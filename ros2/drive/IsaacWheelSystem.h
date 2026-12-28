#pragma once

#include "DriveArbiter.h"
#include <hardware_interface/system_interface.hpp>
#include <array>

namespace milo {

// Accessed only on the control thread, once per encoder sample.
struct DriveCycle {
    DriveArbiter arbiter;
    std::array<double, 2> position{};
    std::array<double, 2> velocity{};
    uint64_t inputId = 0;
};

class IsaacWheelSystem final : public hardware_interface::SystemInterface {
public:
    explicit IsaacWheelSystem(DriveCycle& cycle) : cycle_(cycle) {}
    hardware_interface::return_type read(const rclcpp::Time&, const rclcpp::Duration&) override;
    hardware_interface::return_type write(const rclcpp::Time&, const rclcpp::Duration&) override;
private:
    DriveCycle& cycle_;
};

} // namespace milo
