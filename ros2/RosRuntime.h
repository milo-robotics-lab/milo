#pragma once

#include "DriveSetup.h"
#include "IsaacDrive.h"

namespace robot_localization {
class Ekf;
template<class T> class RosFilter;
}

namespace milo {

class NavigationGoalManager;

class RosRuntime {
public:
    RosRuntime(rclcpp::Executor::SharedPtr executor, WheelGeometry geometry,
               std::shared_ptr<IsaacDrive> drive);
    ~RosRuntime();

private:
    void step();
    void stopManager();
    void createFilter();

    rclcpp::Executor::SharedPtr executor_;
    WheelGeometry geometry_;
    std::shared_ptr<IsaacDrive> drive_;
    DriveCycle cycle_;
    std::unique_ptr<NavigationGoalManager> navigation_;
    std::shared_ptr<controller_manager::ControllerManager> manager_;
    std::shared_ptr<robot_localization::RosFilter<robot_localization::Ekf>> filter_;
    bool initialized_ = false;
    double previous_ = -1;
    rclcpp::TimerBase::SharedPtr timer_;
};

} // namespace milo
