#include "MiloStaticTransforms.h"
#include <geometry_msgs/msg/transform_stamped.hpp>
#include <rclcpp/rclcpp.hpp>
#include <tf2/LinearMath/Quaternion.hpp>
#include <tf2_ros/static_transform_broadcaster.hpp>
#include <stdexcept>
#include <string>
#include <vector>

void milo::publishFrames(rclcpp::Node& node, tf2_ros::StaticTransformBroadcaster& broadcaster) {
    std::vector<geometry_msgs::msg::TransformStamped> transforms;
    const auto stamp = node.now();
    for (const auto& child : node.declare_parameter<std::vector<std::string>>("frames")) {
        const auto pose = node.declare_parameter<std::vector<double>>(child);
        if (pose.size() != 6) {
            RCLCPP_ERROR(node.get_logger(), "Expected XYZ and roll, pitch, yaw for %s", child.c_str());
            throw std::invalid_argument("Invalid transform");
        }
        auto& frame = transforms.emplace_back();
        frame.header.stamp = stamp;
        frame.header.frame_id = child == "camera_optical_frame" ? "camera_link" : "base_link";
        frame.child_frame_id = child;
        auto& t = frame.transform;
        t.translation.x = pose[0];
        t.translation.y = pose[1];
        t.translation.z = pose[2];
        tf2::Quaternion q;
        q.setRPY(pose[3], pose[4], pose[5]);
        t.rotation.x = q.x();
        t.rotation.y = q.y();
        t.rotation.z = q.z();
        t.rotation.w = q.w();
    }

    // Keep the complete tree available to late subscribers in one retained sample.
    broadcaster.sendTransform(transforms);
}
