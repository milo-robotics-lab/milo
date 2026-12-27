#include "RosRuntime.h"

namespace milo {

RosRuntime::RosRuntime(rclcpp::Executor::SharedPtr executor, WheelGeometry geometry,
                       std::shared_ptr<IsaacDrive> drive)
    : executor_(std::move(executor)), geometry_(geometry), drive_(std::move(drive)),
      manager_(createDriveManager(executor_, *drive_, geometry_, cycle_)) {
    executor_->add_node(drive_);
    timer_ = drive_->create_wall_timer(IsaacDrive::pollInterval, [this] { step(); });
}

RosRuntime::~RosRuntime() {
    timer_.reset();
    drive_->stop();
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

void RosRuntime::step() {
    IsaacDrive::Sample sample;
    const auto now = manager_->now();
    switch (drive_->poll(now.nanoseconds(), sample)) {
    case IsaacDrive::Status::Waiting:
        return;
    case IsaacDrive::Status::Reset:
        stopManager();
        cycle_ = DriveCycle();
        previous_ = -1;
        manager_ = createDriveManager(executor_, *drive_, geometry_, cycle_);
        return;
    case IsaacDrive::Status::Ready:
        break;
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
