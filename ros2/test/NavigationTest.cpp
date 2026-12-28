#include <nav2_msgs/action/navigate_to_pose.hpp>
#include <rclcpp_action/rclcpp_action.hpp>
#include <geometry_msgs/msg/twist.hpp>
#include <gtest/gtest.h>
#include <nav_msgs/msg/path.hpp>
#include <rclcpp/rclcpp.hpp>
#include <cmath>
#include <cstdlib>
#include <thread>

namespace milo {
using namespace std::chrono_literals;

TEST(NavigationTest, RoomDrivePlansAndPreviewsMotion) {
    const auto live = std::getenv("MILO_TEST_ROOM");
    if (!live || std::string(live) != "1") GTEST_SKIP() << "Requires RoomDrive with an active map";
    rclcpp::init(0, nullptr);
    auto node = std::make_shared<rclcpp::Node>("navigation_test");
    bool planned = false, commanded = false;
    auto plan = node->create_subscription<nav_msgs::msg::Path>("/plan", 10,
        [&](const nav_msgs::msg::Path& path) {
            if (path.header.frame_id != "map" || path.poses.size() < 5) return;
            const auto& end = path.poses.back().pose.position;
            planned |= std::hypot(end.x - 1., end.y) < .15;
        });
    auto velocity = node->create_subscription<geometry_msgs::msg::Twist>("/nav2/cmd_vel", 10,
        [&](const geometry_msgs::msg::Twist& cmd) {
            // A curved route may require an initial pivot.
            commanded |= planned && (cmd.linear.x > 0 || std::abs(cmd.angular.z) > .01);
        });
    using Navigate = nav2_msgs::action::NavigateToPose;
    auto client = rclcpp_action::create_client<Navigate>(node, "/navigate_to_pose");
    auto waitFor = [&](auto ready) {
        auto deadline = std::chrono::steady_clock::now() + 12s;
        while (std::chrono::steady_clock::now() < deadline) {
            rclcpp::spin_some(node);
            if (ready()) return true;
            std::this_thread::sleep_for(20ms);
        }
        return false;
    };
    bool ready = waitFor([&] {
        return client->action_server_is_ready() && velocity->get_publisher_count() && plan->get_publisher_count();
    });
    EXPECT_TRUE(ready);
    if (ready) {
        Navigate::Goal target;
        target.pose.header.frame_id = "map";
        target.pose.pose.position.x = 1;
        target.pose.pose.orientation.w = 1;
        auto sent = client->async_send_goal(target);
        if (rclcpp::spin_until_future_complete(node, sent, 5s) == rclcpp::FutureReturnCode::SUCCESS && sent.get()) {
            waitFor([&] { return commanded; });
            auto cancel = client->async_cancel_goal(sent.get());
            EXPECT_EQ(rclcpp::spin_until_future_complete(node, cancel, 5s), rclcpp::FutureReturnCode::SUCCESS);
        } else {
            ADD_FAILURE() << "Nav2 did not accept the preview goal";
        }
        EXPECT_TRUE(planned);
        EXPECT_TRUE(commanded);
    }
    rclcpp::shutdown();
}
} // namespace milo
