#include "NavigationGoalManager.h"
#include <rclcpp/rclcpp.hpp>

namespace milo {

NavigationGoalManager::NavigationGoalManager(rclcpp::Node& node, DriveArbiter& arbiter)
    : arbiter_(arbiter), client_(rclcpp_action::create_client<Navigate>(&node, "/navigate_to_pose")) {
    goals_ = node.create_subscription<Pose>("/goal_pose", 1, [this](const Pose& pose) {
        if (pose.header.frame_id != "map" || !now_ || !client_->action_server_is_ready() ||
            !arbiter_.requestNavigation(DriveClock::now())) return;
        pending_ = pose;
    });
    velocity_ = node.create_subscription<Twist>("/nav2/cmd_vel", 1, [this](const Twist& msg) {
        if (!active_ || pending_ || canceling_ || !arbiter_.navigating()) return;
        if (msg.header.stamp.sec < 0 || msg.header.stamp.nanosec >= 1000000000) return;
        const auto stamp = rclcpp::Time(msg.header.stamp).nanoseconds();
        const auto age = std::chrono::nanoseconds(now_ - stamp);
        if (stamp <= lastStamp_ || age >= DriveArbiter::timeout || age < -std::chrono::milliseconds(40)) return;
        lastStamp_ = stamp;
        const auto received = DriveClock::now();
        arbiter_.accept({DriveSource::Autonomous, received - std::max(age, std::chrono::nanoseconds::zero()),
                         msg.twist.linear.x, msg.twist.angular.z, uint64_t(stamp)}, received);
    });
}

void NavigationGoalManager::update(int64_t simulationNs) {
    now_ = simulationNs;
    const auto now = DriveClock::now();
    if (arbiter_.navigating() && !arbiter_.select(now).input_id) arbiter_.revokeNavigation();
    if (!arbiter_.navigating()) pending_.reset();
    // Nav2 twists have no goal ID. Serialize goals, block output during cancellation
    // and reject samples stamped before the next goal was accepted.
    if (active_ && !canceling_ && (pending_ || !arbiter_.navigating())) {
        canceling_ = true;
        client_->async_cancel_goal(active_);
    }
    if (pending_ && !active_ && !sending_) send();
}

void NavigationGoalManager::send() {
    Navigate::Goal goal;
    goal.pose = *pending_;
    pending_.reset();
    sending_ = true;
    Client::SendGoalOptions options;
    options.goal_response_callback = [this](Handle::SharedPtr handle) {
        sending_ = false;
        active_ = handle;
        lastStamp_ = now_;
        if (!handle) finish();
    };
    options.result_callback = [this](const Handle::WrappedResult&) { finish(); };
    client_->async_send_goal(goal, options);
}

void NavigationGoalManager::finish() {
    active_.reset();
    canceling_ = false;
    if (!pending_) arbiter_.revokeNavigation();
}

} // namespace milo
