#include "DriveArbiterController.h"

namespace milo {

controller_interface::CallbackReturn DriveArbiterController::on_init() {
    manual_ = get_node()->create_subscription<Twist>("/drive/manual", 1,
        [this](const Twist& msg) { receive(msg, false); });
    idle_ = get_node()->create_subscription<Twist>("/drive/idle", 1,
        [this](const Twist& msg) { receive(msg, true); });
    return controller_interface::CallbackReturn::SUCCESS;
}

void DriveArbiterController::receive(const Twist& msg, bool idle) {
    // The bridge stamps input at capture, before DDS transport. Never refresh a late command.
    if (msg.header.stamp.sec <= 0 || msg.header.stamp.nanosec >= 1000000000) return;
    const auto stamp = rclcpp::Time(msg.header.stamp, RCL_SYSTEM_TIME);
    const auto age = std::chrono::nanoseconds((wallClock_.now() - stamp).nanoseconds());
    if (age.count() < 0 || age >= DriveArbiter::timeout) return;
    const auto received = DriveClock::now();
    cycle_.arbiter.accept({DriveSource::Manual, received - age,
                           msg.twist.linear.x, msg.twist.angular.z, uint64_t(stamp.nanoseconds()), idle},
                          received);
}

controller_interface::InterfaceConfiguration DriveArbiterController::command_interface_configuration() const {
    return {controller_interface::interface_configuration_type::INDIVIDUAL,
            {"milo_drive/linear/velocity", "milo_drive/angular/velocity"}};
}

controller_interface::InterfaceConfiguration DriveArbiterController::state_interface_configuration() const {
    return {controller_interface::interface_configuration_type::NONE, {}};
}

controller_interface::return_type DriveArbiterController::update(const rclcpp::Time&, const rclcpp::Duration&) {
    const auto command = cycle_.arbiter.select(DriveClock::now());
    if (!command_interfaces_[0].set_value(command.forward_mps) ||
        !command_interfaces_[1].set_value(command.yaw_rad_s))
        return controller_interface::return_type::ERROR;
    // Both sources share a single ordered stream of authorized wheel targets.
    cycle_.inputId = command.input_id ? uint64_t(wallClock_.now().nanoseconds()) : 0;
    return controller_interface::return_type::OK;
}

} // namespace milo
