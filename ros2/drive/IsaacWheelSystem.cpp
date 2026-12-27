#include "IsaacWheelSystem.h"

namespace milo {

hardware_interface::return_type IsaacWheelSystem::read(const rclcpp::Time&, const rclcpp::Duration&) {
    set_state("left_wheel/position", cycle_.position[0]);
    set_state("right_wheel/position", cycle_.position[1]);
    return hardware_interface::return_type::OK;
}

hardware_interface::return_type IsaacWheelSystem::write(const rclcpp::Time&, const rclcpp::Duration&) {
    cycle_.velocity = {get_command("left_wheel/velocity"), get_command("right_wheel/velocity")};
    return hardware_interface::return_type::OK;
}

} // namespace milo
