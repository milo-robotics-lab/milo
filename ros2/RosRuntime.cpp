#include "RosRuntime.h"
#include "NavigationGoalManager.h"
#include <robot_localization/ros_filter_types.hpp>

namespace milo {

RosRuntime::RosRuntime(rclcpp::Executor::SharedPtr executor, WheelGeometry geometry,
                       std::shared_ptr<IsaacDrive> drive)
    : executor_(std::move(executor)), geometry_(geometry), drive_(std::move(drive)),
      manager_(createDriveManager(executor_, *drive_, geometry_, cycle_)) {
    executor_->add_node(drive_);
    navigation_ = std::make_unique<NavigationGoalManager>(*drive_, cycle_.arbiter);
    createFilter();
    timer_ = drive_->create_wall_timer(IsaacDrive::pollInterval, [this] { step(); });
}

RosRuntime::~RosRuntime() {
    timer_.reset();
    drive_->stop();
    if (initialized_) executor_->remove_node(filter_);
    stopManager();
    executor_->remove_node(drive_);
}

void RosRuntime::stopManager() {
    if (manager_ && rclcpp::ok()) {
        manager_->shutdown_controllers();
        executor_->remove_node(manager_);
    }
    manager_.reset();
}

void RosRuntime::createFilter() {
    // State order: position, orientation, linear velocity, angular velocity, acceleration.
    rclcpp::NodeOptions options;
    options.arguments({"milo_ekf"}).use_global_arguments(false).parameter_overrides({
        {"use_sim_time", true}, {"frequency", 30.0}, {"two_d_mode", true},
        {"world_frame", "odom"}, {"odom_frame", "odom"}, {"base_link_frame", "base_link"},
        {"publish_tf", true},
        {"odom0", "/wheel/odometry"}, {"odom0_queue_size", 10},
        {"odom0_config", std::vector<bool>{
            false, false, false, false, false, false,
            true, true, false, false, false, true, false, false, false}},
        {"imu0", "/imu/data"}, {"imu0_queue_size", 10},
        {"imu0_config", std::vector<bool>{
            false, false, false, false, false, false,
            false, false, false, false, false, true, false, false, false}}
    });
    filter_ = std::make_shared<robot_localization::RosEkf>(options);
    initialized_ = false;
}

void RosRuntime::step() {
    IsaacDrive::Sample sample;
    const auto now = manager_->now();
    navigation_->update(now.nanoseconds());
    switch (drive_->poll(now.nanoseconds(), sample)) {
    case IsaacDrive::Status::Waiting:
        return;
    case IsaacDrive::Status::Reset:
        if (initialized_) executor_->remove_node(filter_);
        filter_.reset();
        createFilter();
        stopManager();
        cycle_ = DriveCycle();
        previous_ = -1;
        manager_ = createDriveManager(executor_, *drive_, geometry_, cycle_);
        return;
    case IsaacDrive::Status::Ready:
        break;
    }

    // initialize() waits for /clock, which this same executor has to publish.
    if (!initialized_ && filter_->get_clock()->started()) {
        filter_->initialize();
        executor_->add_node(filter_);
        initialized_ = true;
    }
    cycle_.position = {sample.left, sample.right};
    if (previous_ < 0) activateDrive(*manager_);
    const auto dt = rclcpp::Duration::from_seconds(previous_ < 0 ?
        1.0 / manager_->get_update_rate() : sample.seconds - previous_);
    previous_ = sample.seconds;
    cycle_.inputId = 0;
    manager_->read(now, dt);
    const auto result = manager_->update(now, dt);
    manager_->write(now, dt);
    if (result == controller_interface::return_type::OK)
        drive_->send(sample, cycle_.inputId, cycle_.velocity);
    else
        drive_->stop();
}

} // namespace milo
