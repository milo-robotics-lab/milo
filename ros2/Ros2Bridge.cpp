#include "Ros2Bridge.h"
#include "Bus.h"
#include "ImuData.h"
#include "LidarScan.h"
#include "WheelOdometry.h"
#include "DriveCommand.h"
#include <cmath>
#include <rclcpp/rclcpp.hpp>
#include <sensor_msgs/msg/imu.hpp>
#include <sensor_msgs/msg/laser_scan.hpp>
#include <nav_msgs/msg/odometry.hpp>
#include <geometry_msgs/msg/twist_stamped.hpp>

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
        using Twist = geometry_msgs::msg::TwistStamped;
        auto manual = node_->create_publisher<Twist>("/drive/manual", 1);
        auto idle = node_->create_publisher<Twist>("/drive/idle", 1);
        manual_ = bus.subscribe(manual_drive, [manual, idle, node = node_](const DriveCommand& input) {
            if (input.source != DriveSource::Manual) return;
            // Preserve the time already spent waiting on the bus across the process boundary.
            const auto now = node->now();
            const auto age = DriveClock::now() - input.issued;
            if (age < DriveClock::duration::zero()) return;
            Twist msg;
            msg.header.stamp = now - rclcpp::Duration(age);
            msg.header.frame_id = "base_link";
            msg.twist.linear.x = input.forward_mps;
            msg.twist.angular.z = input.yaw_rad_s;
            (input.idle ? idle : manual)->publish(msg);
        });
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
            // Provisional simulated gyro standard deviation of 0.02 rad/s per axis.
            msg.angular_velocity_covariance = {0.0004, 0., 0., 0., 0.0004, 0., 0., 0., 0.0004};
            auto& q = msg.orientation;
            q.x = sample.orientation_xyzw[0];
            q.y = sample.orientation_xyzw[1];
            q.z = sample.orientation_xyzw[2];
            q.w = sample.orientation_xyzw[3];
            imu->publish(msg);
        });
        auto odom = node_->create_subscription<nav_msgs::msg::Odometry>("/wheel/odometry", 1,
            [&bus, last = std::make_shared<WheelOdometry>()](const nav_msgs::msg::Odometry& msg) {
                auto& pose = *last;
                const auto seconds = rclcpp::Time(msg.header.stamp).seconds();
                if (!pose.session || seconds < pose.simulation_s)
                    pose = WheelOdometry{pose.session + 1, 0, 0, 0, 0, 0, 0, 0};
                ++pose.sequence;
                pose.simulation_s = seconds;
                pose.x_m = msg.pose.pose.position.x;
                pose.y_m = msg.pose.pose.position.y;
                const auto& q = msg.pose.pose.orientation;
                const double yaw = 2 * std::atan2(q.z, q.w);
                pose.yaw_rad += std::remainder(yaw - pose.yaw_rad, 2 * std::acos(-1.0));
                pose.forward_mps = msg.twist.twist.linear.x;
                pose.yaw_rad_s = msg.twist.twist.angular.z;
                bus.publish(wheel_odometry, pose);
            });
        rclcpp::ExecutorOptions options;
        options.context = context_;
        auto executor = std::make_shared<rclcpp::executors::SingleThreadedExecutor>(options);
        executor->add_node(node_);
        running_ = true;
        receiver_ = std::thread([this, executor, odom] {
            while (running_) executor->spin_once(std::chrono::milliseconds(20));
        });
    } catch (...) {
        stop();
        throw;
    }
}

void Ros2Bridge::stop() noexcept {
    scans_.close();
    inertial_.close();
    manual_.close();
    running_ = false;
    if (receiver_.joinable()) receiver_.join();
    node_.reset();
    if (context_ && context_->is_valid()) context_->shutdown("Milo stopped");
    context_.reset();
}

} // namespace milo
