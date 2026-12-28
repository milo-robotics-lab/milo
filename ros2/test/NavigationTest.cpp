#include <action_msgs/msg/goal_status_array.hpp>
#include <geometry_msgs/msg/pose_stamped.hpp>
#include <geometry_msgs/msg/twist_stamped.hpp>
#include <gtest/gtest.h>
#include <nav_msgs/msg/odometry.hpp>
#include <nav_msgs/msg/path.hpp>
#include <rclcpp/rclcpp.hpp>
#include <cmath>
#include <cstdlib>
#include <thread>

namespace milo {
using namespace std::chrono_literals;

TEST(NavigationTest, RoomDriveReachesRvizGoalAndStops) {
    const auto live = std::getenv("MILO_TEST_ROOM");
    if (!live || std::string(live) != "1") GTEST_SKIP() << "Requires fresh RoomDrive and SDL viewer";
    rclcpp::init(0, nullptr);
    auto node = std::make_shared<rclcpp::Node>("navigation_test");
    auto goal = node->create_publisher<geometry_msgs::msg::PoseStamped>("/goal_pose", 1);
    auto brake = node->create_publisher<geometry_msgs::msg::TwistStamped>("/drive/manual", 1);
    bool planned = false, succeeded = false;
    auto plan = node->create_subscription<nav_msgs::msg::Path>("/plan", 10,
        [&](const nav_msgs::msg::Path& path) {
            if (path.header.frame_id != "map" || path.poses.size() < 5) return;
            const auto& end = path.poses.back().pose.position;
            planned |= std::hypot(end.x - 1., end.y) < .15;
        });
    using Status = action_msgs::msg::GoalStatus;
    auto status = node->create_subscription<action_msgs::msg::GoalStatusArray>(
        "/navigate_to_pose/_action/status", 10, [&](const action_msgs::msg::GoalStatusArray& msg) {
            if (planned && !msg.status_list.empty())
                succeeded = msg.status_list.back().status == Status::STATUS_SUCCEEDED;
        });
    using Odometry = nav_msgs::msg::Odometry;
    bool atStart = false;
    int stopped = 0;
    auto wheels = node->create_subscription<Odometry>("/wheel/odometry", 10, [&](const Odometry& msg) {
        const auto& p = msg.pose.pose.position;
        const auto& v = msg.twist.twist;
        atStart = std::hypot(p.x, p.y) < .05;
        if (succeeded && std::hypot(p.x - 1., p.y) < .15 &&
            std::abs(v.linear.x) < .02 && std::abs(v.angular.z) < .05) ++stopped;
        else stopped = 0;
    });
    auto waitFor = [&](auto ready) {
        auto deadline = std::chrono::steady_clock::now() + 20s;
        while (std::chrono::steady_clock::now() < deadline) {
            rclcpp::spin_some(node);
            if (ready()) return true;
            std::this_thread::sleep_for(20ms);
        }
        return false;
    };
    const bool ready = waitFor([&] {
        return atStart && goal->get_subscription_count() && brake->get_subscription_count() &&
               plan->get_publisher_count() && status->get_publisher_count();
    });
    EXPECT_TRUE(ready);
    if (ready) {
        geometry_msgs::msg::PoseStamped target;
        target.header.frame_id = "map";
        target.pose.position.x = 1;
        target.pose.orientation.w = 1;
        goal->publish(target);
        if (!waitFor([&] { return stopped >= 5; })) {
            geometry_msgs::msg::TwistStamped stop;
            stop.header.stamp = node->now();
            brake->publish(stop);
            brake->wait_for_all_acked(1s);
        }
        EXPECT_TRUE(planned);
        EXPECT_TRUE(succeeded);
        EXPECT_GE(stopped, 5);
    }
    rclcpp::shutdown();
}
} // namespace milo
