#include <gtest/gtest.h>
#include <rclcpp/rclcpp.hpp>
#include <sensor_msgs/msg/imu.hpp>
#include <sensor_msgs/msg/laser_scan.hpp>
#include <nav_msgs/msg/odometry.hpp>
#include <nav_msgs/msg/occupancy_grid.hpp>
#include <rosgraph_msgs/msg/clock.hpp>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <thread>

namespace {
using namespace std::chrono_literals;

TEST(Ros2DeliveryTest, RoomMapContainsFreeSpaceAndObstacles) {
    rclcpp::init(0, nullptr);
    auto node = std::make_shared<rclcpp::Node>("milo_map_test");
    bool mapped = false;
    auto map = node->create_subscription<nav_msgs::msg::OccupancyGrid>("/map",
        rclcpp::QoS(1).transient_local(), [&](const nav_msgs::msg::OccupancyGrid& grid) {
            EXPECT_EQ(grid.header.frame_id, "map");
            EXPECT_EQ(grid.data.size(), grid.info.width * grid.info.height);
            mapped = std::count(grid.data.begin(), grid.data.end(), 0) > 100 &&
                     std::count(grid.data.begin(), grid.data.end(), 100) > 10;
        });
    const auto deadline = std::chrono::steady_clock::now() + 12s;
    while (!mapped && std::chrono::steady_clock::now() < deadline) {
        rclcpp::spin_some(node);
        std::this_thread::sleep_for(20ms);
    }
    EXPECT_TRUE(mapped);
    rclcpp::shutdown();
}

TEST(Ros2DeliveryTest, StationaryRoomSensorsReachIndependentNode) {
    const char* expected = std::getenv("MILO_EXPECT_FRONT_M");
    const double front = expected ? std::stod(expected) : 4.393;
    auto context = std::make_shared<rclcpp::Context>();
    context->init(0, nullptr);
    auto node = std::make_shared<rclcpp::Node>("milo_delivery_test", rclcpp::NodeOptions().context(context));
    rclcpp::ExecutorOptions options;
    options.context = context;
    rclcpp::executors::SingleThreadedExecutor executor(options);
    executor.add_node(node);
    unsigned scans = 0, imus = 0, poses = 0, clocks = 0;
    double scanTime = -1, imuTime = -1, poseTime = -1, clockTime = -1;
    float measured = 0;
    double gravity = 0;
    auto advance = [](double& previous, const builtin_interfaces::msg::Time& stamp) {
        double seconds = rclcpp::Time(stamp).seconds();
        EXPECT_GT(seconds, previous);
        previous = seconds;
    };
    auto laser = node->create_subscription<sensor_msgs::msg::LaserScan>("/scan", rclcpp::SensorDataQoS(),
        [&](const sensor_msgs::msg::LaserScan& m) {
            advance(scanTime, m.header.stamp);
            EXPECT_EQ(m.header.frame_id, "lidar_link");
            ASSERT_EQ(m.ranges.size(), 360u);
            EXPECT_NEAR(m.angle_min+180*m.angle_increment, 0., 1e-5);
            EXPECT_NEAR(m.angle_min+359*m.angle_increment, m.angle_max, 1e-5);
            EXPECT_FLOAT_EQ(m.range_min, .1f);
            EXPECT_FLOAT_EQ(m.range_max, 12.f);
            measured = m.ranges[180];
            EXPECT_NEAR(measured, front, .03);
            ++scans;
        });
    auto imu = node->create_subscription<sensor_msgs::msg::Imu>("/imu/data", rclcpp::SensorDataQoS(),
        [&](const sensor_msgs::msg::Imu& m) {
            advance(imuTime, m.header.stamp);
            EXPECT_EQ(m.header.frame_id, "imu_link");
            gravity = m.linear_acceleration.z;
            EXPECT_NEAR(gravity, 9.80665, .1);
            EXPECT_NEAR(m.angular_velocity.z, 0., .02);
            const auto& q = m.orientation;
            EXPECT_NEAR(q.x*q.x + q.y*q.y + q.z*q.z + q.w*q.w, 1., .01);
            ++imus;
        });
    auto odom = node->create_subscription<nav_msgs::msg::Odometry>("/wheel/odometry", 10,
        [&](const nav_msgs::msg::Odometry& m) {
            advance(poseTime, m.header.stamp);
            EXPECT_EQ(m.header.frame_id, "odom");
            EXPECT_EQ(m.child_frame_id, "base_link");
            EXPECT_NEAR(m.twist.twist.linear.x, 0., .02);
            ++poses;
        });
    auto clock = node->create_subscription<rosgraph_msgs::msg::Clock>("/clock", rclcpp::ClockQoS(),
        [&](const rosgraph_msgs::msg::Clock& m) {
            advance(clockTime, m.clock);
            ++clocks;
        });
    auto deadline = std::chrono::steady_clock::now() + 12s;
    while (std::chrono::steady_clock::now() < deadline) {
        executor.spin_some();
        if (scans >= 20 && imus >= 60 && poses >= 10 && clocks >= 10) break;
        std::this_thread::sleep_for(5ms);
    }
    EXPECT_GE(scans, 20u);
    EXPECT_GE(imus, 60u);
    EXPECT_GE(poses, 10u);
    EXPECT_GE(clocks, 10u);
    EXPECT_NEAR(scanTime, clockTime, .25);
    EXPECT_NEAR(imuTime, clockTime, .25);
    EXPECT_NEAR(poseTime, clockTime, .1);
    RecordProperty("scans", scans);
    RecordProperty("imus", imus);
    RecordProperty("odometry", poses);
    RecordProperty("clocks", clocks);
    RecordProperty("front_m", std::to_string(measured));
    RecordProperty("gravity", std::to_string(gravity));
    RecordProperty("last_clock_s", std::to_string(clockTime));
    executor.remove_node(node);
    context->shutdown("test complete");
}
} // namespace
