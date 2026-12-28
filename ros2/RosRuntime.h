#pragma once

#include "DriveSetup.h"
#include "IsaacDrive.h"

namespace milo {

class RosRuntime {
public:
    RosRuntime(rclcpp::Executor::SharedPtr executor, WheelGeometry geometry,
               std::shared_ptr<IsaacDrive> drive);
    ~RosRuntime();

private:
    void step();
    void stopManager();

    rclcpp::Executor::SharedPtr executor_;
    WheelGeometry geometry_;
    std::shared_ptr<IsaacDrive> drive_;
    DriveCycle cycle_;
    std::shared_ptr<controller_manager::ControllerManager> manager_;
    double previous_ = -1;
    rclcpp::TimerBase::SharedPtr timer_;
};

} // namespace milo
