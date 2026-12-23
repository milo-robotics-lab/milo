#include "Ros2Bridge.h"
#include "Bus.h"
#include "ImuData.h"
#include "LidarScan.h"
#include "WheelOdometry.h"
#include <cmath>
#include <rclcpp/rclcpp.hpp>
#include <sensor_msgs/msg/imu.hpp>
#include <sensor_msgs/msg/laser_scan.hpp>
#include <nav_msgs/msg/odometry.hpp>
#include <rosgraph_msgs/msg/clock.hpp>

namespace milo {
namespace {

builtin_interfaces::msg::Time stamp(double seconds) {
    return rclcpp::Time(std::llround(seconds * 1e9), RCL_ROS_TIME);
}

} // namespace

void Ros2Bridge::start(Bus& bus) {
    if (context_) throw std::logic_error("ROS bridge already running");
    try {
        context_ = std::make_shared<rclcpp::Context>();
        context_->init(0, nullptr);
        node_ = std::make_shared<rclcpp::Node>("milo_bridge", rclcpp::NodeOptions().context(context_));
        auto laser = node_->create_publisher<sensor_msgs::msg::LaserScan>("/scan", rclcpp::SensorDataQoS());
        auto imu = node_->create_publisher<sensor_msgs::msg::Imu>("/imu/data", rclcpp::SensorDataQoS());
        auto odom = node_->create_publisher<nav_msgs::msg::Odometry>("/wheel/odometry", 10);
        auto clock = node_->create_publisher<rosgraph_msgs::msg::Clock>("/clock", rclcpp::ClockQoS());

        // Publish directly from each Bus worker. No ROS subscription callbacks yet.
        scans_ = bus.subscribe(lidar_scan, [laser](const LidarScan& sample) {
            if (sample.ranges_m.empty()) return;
            sensor_msgs::msg::LaserScan msg;
            msg.header.stamp = stamp(sample.simulation_s);
            msg.header.frame_id = sample.frame_id;
            msg.angle_min = sample.angle_min_rad;
            msg.angle_increment = sample.angle_increment_rad;
            msg.angle_max = sample.angle_min_rad + (sample.ranges_m.size()-1)*sample.angle_increment_rad;
            msg.range_min = sample.range_min_m;
            msg.range_max = sample.range_max_m;
            msg.scan_time = 0.1f; // MiloSensors.SCAN_HZ = 10, all beams at one pose
            msg.ranges = sample.ranges_m;
            laser->publish(msg);
        });
        inertial_ = bus.subscribe(imu_data, [imu](const ImuData& sample) {
            sensor_msgs::msg::Imu msg;
            msg.header.stamp = stamp(sample.simulation_s);
            msg.header.frame_id = sample.frame_id;
            auto& a = msg.linear_acceleration;
            a.x = sample.acceleration_mps2[0];
            a.y = sample.acceleration_mps2[1];
            a.z = sample.acceleration_mps2[2];
            auto& w = msg.angular_velocity;
            w.x = sample.angular_velocity_rad_s[0];
            w.y = sample.angular_velocity_rad_s[1];
            w.z = sample.angular_velocity_rad_s[2];
            auto& q = msg.orientation;
            q.x = sample.orientation_xyzw[0];
            q.y = sample.orientation_xyzw[1];
            q.z = sample.orientation_xyzw[2];
            q.w = sample.orientation_xyzw[3];
            imu->publish(msg);
        });
        wheels_ = bus.subscribe(wheel_odometry, [odom, clock](const WheelOdometry& sample) {
            rosgraph_msgs::msg::Clock tick;
            tick.clock = stamp(sample.simulation_s);
            clock->publish(tick);
            nav_msgs::msg::Odometry msg;
            msg.header.stamp = tick.clock;
            msg.header.frame_id = "odom";
            msg.child_frame_id = "base_link"; // rear axle midpoint
            msg.pose.pose.position.x = sample.x_m;
            msg.pose.pose.position.y = sample.y_m;
            msg.pose.pose.orientation.z = std::sin(sample.yaw_rad/2);
            msg.pose.pose.orientation.w = std::cos(sample.yaw_rad/2);
            msg.twist.twist.linear.x = sample.forward_mps;
            msg.twist.twist.angular.z = sample.yaw_rad_s;
            odom->publish(msg);
        });
    } catch (...) {
        stop();
        throw;
    }
}

void Ros2Bridge::stop() noexcept {
    scans_.close();
    inertial_.close();
    wheels_.close();
    node_.reset();
    if (context_ && context_->is_valid()) context_->shutdown("Milo stopped");
    context_.reset();
}

} // namespace milo
