#pragma once

#include "IsaacWheelSystem.h"
#include <geometry_msgs/msg/twist_stamped.hpp>
#include <controller_interface/controller_interface.hpp>

namespace milo {

// Controller Manager claims the drive controller's two input references for us.
class DriveArbiterController final : public controller_interface::ControllerInterface {
public:
    explicit DriveArbiterController(DriveCycle& cycle) : cycle_(cycle) {}
    controller_interface::CallbackReturn on_init() override;
    controller_interface::InterfaceConfiguration command_interface_configuration() const override;
    controller_interface::InterfaceConfiguration state_interface_configuration() const override;
    controller_interface::return_type update(const rclcpp::Time&, const rclcpp::Duration&) override;
private:
    using Twist = geometry_msgs::msg::TwistStamped;
    DriveCycle& cycle_;
    rclcpp::Clock wallClock_{RCL_SYSTEM_TIME};
    rclcpp::Subscription<Twist>::SharedPtr manual_;
    rclcpp::Subscription<Twist>::SharedPtr idle_;
    void receive(const Twist& msg, bool idle);
};

} // namespace milo
