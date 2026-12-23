#include "Bus.h"
#include "DriveManager.h"
#include <condition_variable>
#include <gtest/gtest.h>

namespace milo {
using namespace std::chrono_literals;

TEST(DriveManagerTest, ManualStopWinsAgainstContinuingAutonomousPublisher) {
    Bus bus;
    std::mutex mutex;
    std::condition_variable changed;
    bool moving = false, stopped = false, resumed = false;
    auto observer = bus.subscribe(wheel_commands, [&](const WheelCommand& wheels) {
        std::lock_guard<std::mutex> guard(mutex);
        if (wheels.input_id == 1 && wheels.left_rpm > 0) moving = true;
        if (wheels.input_id == 2 && wheels.left_rpm == 0 && wheels.right_rpm == 0) stopped = true;
        if (stopped && (wheels.left_rpm || wheels.right_rpm)) resumed = true;
        changed.notify_all();
    });
    DriveManager manager({.1, .4}, true);
    manager.start(bus);
    bus.publish(autonomous_drive, {DriveSource::Autonomous, DriveClock::now(), .3, 0, 1});
    std::unique_lock<std::mutex> guard(mutex);
    ASSERT_TRUE(changed.wait_for(guard, 1s, [&] { return moving; }));
    bus.publish(manual_drive, {DriveSource::Manual, DriveClock::now(), 0, 0, 2});
    bus.publish(autonomous_drive, {DriveSource::Autonomous, DriveClock::now(), .3, 0, 3});
    ASSERT_TRUE(changed.wait_for(guard, 1s, [&] { return stopped; }));
    for (int i = 0; i < 6; ++i) {
        bus.publish(autonomous_drive, {DriveSource::Autonomous, DriveClock::now(), .3, 0, 3});
        ASSERT_FALSE(changed.wait_for(guard, 50ms, [&] { return resumed; }));
    }
}

} // namespace milo
