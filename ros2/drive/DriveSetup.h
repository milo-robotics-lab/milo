#pragma once

#include "IsaacWheelSystem.h"
#include "WheelGeometry.h"
#include <controller_manager/controller_manager.hpp>

namespace milo {

std::shared_ptr<controller_manager::ControllerManager> createDriveManager(
    rclcpp::Executor::SharedPtr executor, rclcpp::Node& host, WheelGeometry geometry, DriveCycle& cycle);

void activateDrive(controller_manager::ControllerManager& manager);

} // namespace milo
