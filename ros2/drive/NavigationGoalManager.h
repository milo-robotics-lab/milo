#pragma once

#include "DriveArbiter.h"
#include <geometry_msgs/msg/twist_stamped.hpp>
#include <nav2_msgs/action/navigate_to_pose.hpp>
#include <rclcpp_action/rclcpp_action.hpp>

namespace milo {

// All callbacks run on the same executor as the drive cycle.
class NavigationGoalManager {
public:
    NavigationGoalManager(rclcpp::Node& node, DriveArbiter& arbiter);
    void update(int64_t simulationNs);

private:
    using Navigate = nav2_msgs::action::NavigateToPose;
    using Client = rclcpp_action::Client<Navigate>;
    using Handle = rclcpp_action::ClientGoalHandle<Navigate>;
    using Pose = geometry_msgs::msg::PoseStamped;
    using Twist = geometry_msgs::msg::TwistStamped;
    void send();
    void finish();

    DriveArbiter& arbiter_;
    Client::SharedPtr client_;
    rclcpp::Subscription<Pose>::SharedPtr goals_;
    rclcpp::Subscription<Twist>::SharedPtr velocity_;
    std::optional<Pose> pending_;
    Handle::SharedPtr active_;
    bool sending_ = false;
    bool canceling_ = false;
    int64_t now_ = 0, lastStamp_ = 0;
};

} // namespace milo
