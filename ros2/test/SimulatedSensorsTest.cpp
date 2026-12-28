#include "Bus.h"
#include "DriveCommand.h"
#include "ImuData.h"
#include "LidarScan.h"
#include "Ros2Bridge.h"
#include "UdpImuReceiver.h"
#include "UdpLidarReceiver.h"
#include "WheelOdometry.h"
#include <cmath>
#include <cstdlib>
#include <gtest/gtest.h>
#include <mutex>
#include <optional>
#include <thread>

namespace milo {
using namespace std::chrono_literals;

TEST(SimulatedSensorsTest, StraightAndTurningMotionReachIndependentBusSubscribers) {
    const char* live = std::getenv("MILO_TEST_ISAAC");
    if (!live || std::string(live) != "1") GTEST_SKIP() << "Requires BusDrive at its initial pose";
    Bus bus;
    std::mutex mutex;
    struct Snapshot {
        ImuData imu{};
        LidarScan lidar{};
        WheelOdometry wheels{};
    } current;
    auto acceleration = bus.subscribe(imu_data, [&](const ImuData& sample) {
        std::lock_guard<std::mutex> lock(mutex);
        current.imu = sample;
    });
    auto ranges = bus.subscribe(lidar_scan, [&](const LidarScan& scan) {
        std::lock_guard<std::mutex> lock(mutex);
        current.lidar = scan;
    });
    auto motion = bus.subscribe(wheel_odometry, [&](const WheelOdometry& pose) {
        std::lock_guard<std::mutex> lock(mutex);
        current.wheels = pose;
    });
    UdpImuReceiver imu;
    UdpLidarReceiver lidar;
    Ros2Bridge bridge;
    imu.start(bus);
    lidar.start(bus);
    bridge.start(bus);
    std::uint64_t id = 0;
    auto drive = [&](double speed, double yaw, std::chrono::milliseconds duration) {
        // Measure motion on the simulation clock, with a wall-time limit if Isaac stalls.
        auto deadline = DriveClock::now() + 5s;
        std::optional<double> start;
        while (DriveClock::now() < deadline) {
            bus.publish(manual_drive, {DriveSource::Manual, DriveClock::now(), speed, yaw, ++id});
            std::this_thread::sleep_for(15ms);
            std::lock_guard<std::mutex> lock(mutex);
            if (!current.wheels.sequence) continue;
            if (!start) start = current.wheels.simulation_s;
            if (current.wheels.simulation_s - *start >= std::chrono::duration<double>(duration).count())
                return current;
        }
        ADD_FAILURE() << "Timed out waiting for ROS wheel odometry";
        return Snapshot{};
    };
    const auto rest = drive(0, 0, 650ms);
    ASSERT_EQ(rest.lidar.ranges_m.size(), 360u);
    // ROS odometry counts clock resets locally. Only the two sensors share Isaac's session ID.
    ASSERT_NE(rest.imu.session, 0u);
    ASSERT_EQ(rest.imu.session, rest.lidar.session);
    ASSERT_GT(rest.wheels.sequence, 0u);
    ASSERT_NEAR(rest.lidar.ranges_m[180], 3.005, .03);
    EXPECT_NEAR(rest.imu.acceleration_mps2[2], 9.80665, .1);
    EXPECT_NEAR(rest.imu.angular_velocity_rad_s[2], 0, .02);

    drive(.35, 0, 450ms);
    const auto straight = drive(0, 0, 400ms);
    const auto left = drive(0, 1, 450ms);
    const auto stopped = drive(0, 0, 450ms);

    ASSERT_EQ(straight.lidar.ranges_m.size(), 360u);
    const auto approach = rest.lidar.ranges_m[180] - straight.lidar.ranges_m[180];
    RecordProperty("front_m", std::to_string(rest.lidar.ranges_m[180]));
    RecordProperty("approach_m", std::to_string(approach));
    RecordProperty("travel_m", std::to_string(straight.wheels.x_m));
    RecordProperty("gyro_z_rad_s", std::to_string(left.imu.angular_velocity_rad_s[2]));
    EXPECT_GT(approach, .05);
    EXPECT_NEAR(approach, straight.wheels.x_m, .05);
    EXPECT_GT(left.imu.angular_velocity_rad_s[2], .5);
    EXPECT_NEAR(left.imu.angular_velocity_rad_s[2], left.wheels.yaw_rad_s, .2);
    EXPECT_NEAR(stopped.imu.angular_velocity_rad_s[2], 0, .02);
    EXPECT_GT(stopped.imu.sequence, rest.imu.sequence);
    EXPECT_GT(stopped.lidar.sequence, rest.lidar.sequence);
    EXPECT_EQ(stopped.imu.session, rest.imu.session);
    EXPECT_EQ(stopped.lidar.session, rest.lidar.session);
    EXPECT_EQ(stopped.wheels.session, rest.wheels.session);
    EXPECT_NEAR(stopped.imu.simulation_s, stopped.wheels.simulation_s, .1);
    EXPECT_NEAR(stopped.lidar.simulation_s, stopped.wheels.simulation_s, .2);
}

} // namespace milo
