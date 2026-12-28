#include "Bus.h"
#include "DriveCommand.h"
#include "ImuData.h"
#include "LidarScan.h"
#include "Ros2Bridge.h"
#include "UdpImuReceiver.h"
#include "UdpLidarReceiver.h"
#include "WheelOdometry.h"
#include <atomic>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <gtest/gtest.h>
#include <mutex>
#include <thread>

namespace milo {
using namespace std::chrono_literals;

class RoomScanTest : public ::testing::Test {
protected:
    Bus bus;
    std::mutex mutex;
    LidarScan scan{};
    ImuData imu{};
    Subscription ranges = bus.subscribe(lidar_scan, [this](const LidarScan& sample) {
        std::lock_guard<std::mutex> lock(mutex);
        scan = sample;
    });
    Subscription attitude = bus.subscribe(imu_data, [this](const ImuData& sample) {
        std::lock_guard<std::mutex> lock(mutex);
        imu = sample;
    });
    UdpLidarReceiver lidar;
    UdpImuReceiver inertial;
    std::uint64_t id = 0;

    void SetUp() override {
        const char* live = std::getenv("MILO_TEST_ROOM");
        if (!live || std::string(live) != "1") GTEST_SKIP() << "Requires RoomDrive at its starting pose";
        lidar.start(bus);
        inertial.start(bus);
        for (int i = 0; i < 100; ++i) {
            std::this_thread::sleep_for(20ms);
            std::lock_guard<std::mutex> lock(mutex);
            if (scan.session && imu.session == scan.session && scan.ranges_m.size() == 360) return;
        }
        FAIL() << "No matching IMU and 360-beam LiDAR samples";
    }

    LidarScan latest() {
        std::lock_guard<std::mutex> lock(mutex);
        return scan;
    }

    void command(double forward, double turn) {
        bus.publish(manual_drive, {DriveSource::Manual, DriveClock::now(), forward, turn, ++id});
    }

    void brake() {
        for (int i = 0; i < 20; ++i) {
            command(0, 0);
            std::this_thread::sleep_for(20ms);
        }
    }

    // Follow one known straight segment, turning first if needed. Terminate on
    // a lost scan, reset or deadline even if the simulated clock stops.
    bool segment(double heading, double frontLimit) {
        const auto start = latest();
        // Allow 16 simulated seconds per leg, with a wall-time bound for a stalled simulator.
        const auto deadline = DriveClock::now() + 60s;
        auto lastScan = DriveClock::now();
        auto sequence = start.sequence;
        bool arrived = false;
        while (DriveClock::now() < deadline) {
            {
                std::lock_guard<std::mutex> lock(mutex);
                if (scan.sequence > sequence) {
                    lastScan = DriveClock::now();
                    sequence = scan.sequence;
                }
                if (scan.simulation_s - start.simulation_s > 16. ||
                    DriveClock::now() - lastScan > 500ms || scan.session != start.session ||
                    imu.session != scan.session || std::abs(imu.simulation_s - scan.simulation_s) > .25 ||
                    scan.ranges_m.size() != 360) break;
                const auto& q = imu.orientation_xyzw;
                const double yaw = std::atan2(2*(q[3]*q[2]+q[0]*q[1]), 1-2*(q[1]*q[1]+q[2]*q[2]));
                const double error = std::remainder(heading-yaw, 2*std::acos(-1.));
                const bool aligned = std::abs(error) < .025;
                const double distance = scan.ranges_m[180] - frontLimit;
                if (!std::isfinite(distance)) break;
                if (aligned && distance <= .025) {
                    arrived = true;
                    break;
                }
                command(aligned ? std::clamp(distance, .1, .35) : 0., std::clamp(2*error, -1., 1.));
            }
            std::this_thread::sleep_for(20ms);
        }
        brake();
        if (!arrived) {
            const auto end = latest();
            ADD_FAILURE() << "Segment stopped after " << end.simulation_s - start.simulation_s
                          << " simulated seconds at heading target " << heading
                          << ", front range " << (end.ranges_m.size() == 360 ? end.ranges_m[180] : -1);
        }
        return arrived;
    }
};

TEST_F(RoomScanTest, StartingScanResolvesBothDoorwaysAndFurniture) {
    const auto r = latest().ranges_m;
    EXPECT_TRUE(std::all_of(r.begin(), r.end(), [](float d) { return std::isfinite(d); }));
    EXPECT_NEAR(r[0], 3., .03);        // west wall
    EXPECT_NEAR(r[90], 2.46, .03);     // media console
    EXPECT_NEAR(r[270], 2.005, .03);   // sofa
    EXPECT_NEAR(r[180], 4.393, .03);   // cabinets through wide opening
    EXPECT_NEAR(r[150], 1.478, .04);   // divider at -30 degrees
    EXPECT_NEAR(r[125], 3.662, .04);   // south wall through narrow opening
    EXPECT_NEAR(r[227], 1.093, .04);   // pot at +47 degrees
    RecordProperty("wide_m", std::to_string(r[180]));
    RecordProperty("narrow_m", std::to_string(r[125]));
}

TEST_F(RoomScanTest, DrivesIntoKitchenAndReturnsThroughNarrowDoorway) {
    ASSERT_NEAR(latest().ranges_m[180], 4.393, .03);
    // Isaac requires a neutral command after startup. Keep sending it through
    // ROS discovery and wait for the drive process to return wheel feedback.
    std::atomic<bool> ready{false};
    auto feedback = bus.subscribe(wheel_odometry, [&](const WheelOdometry&) { ready = true; });
    Ros2Bridge bridge;
    bridge.start(bus);
    const auto deadline = DriveClock::now() + 5s;
    while (!ready && DriveClock::now() < deadline) {
        command(0, 0);
        std::this_thread::sleep_for(20ms);
    }
    ASSERT_TRUE(ready.load()) << "No ROS wheel odometry";
    brake();
    const double pi = std::acos(-1.);
    ASSERT_TRUE(segment(0., 1.65));
    const auto kitchen = latest().ranges_m;
    ASSERT_NEAR(kitchen[180], 1.65, .12);
    EXPECT_NEAR(kitchen[0], 5.74, .15);
    RecordProperty("kitchen_front_m", std::to_string(kitchen[180]));
    // At the turn, allow for the 0.125 m offset from the axle to the sensor.
    ASSERT_TRUE(segment(-pi/2, .925));
    ASSERT_NEAR(latest().ranges_m[180], .925, .12);
    ASSERT_TRUE(segment(-pi, 3.35));
    const auto living = latest().ranges_m;
    EXPECT_NEAR(living[180], 3.35, .12);
    EXPECT_NEAR(living[90], 4.95, .15); // north wall
    EXPECT_NEAR(living[270], 1.05, .15); // south wall
    RecordProperty("return_front_m", std::to_string(living[180]));
}

} // namespace milo
