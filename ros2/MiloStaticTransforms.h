#pragma once

#include <rclcpp/rclcpp.hpp>
#include <tf2_ros/static_transform_broadcaster.hpp>

namespace milo {
void publishFrames(rclcpp::Node& node, tf2_ros::StaticTransformBroadcaster& broadcaster);
}
