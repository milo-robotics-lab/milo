#include "Bus.h"
#include "DriveManager.h"
#include "SimulatedMotorDriver.h"
#include <condition_variable>
#include <gtest/gtest.h>
#include <sstream>

namespace milo {
using namespace std::chrono_literals;

class SimulatedMotorDriverTest : public ::testing::Test {
protected:
    Bus bus;
    std::mutex mutex;
    std::condition_variable changed;
    std::uint64_t id = 0, session = 0, sequence = 0;
    double left = 0, right = 0;
    std::optional<WheelOdometry> pose;
    Subscription measured;
    LoopbackSocket isaac{0, [this](std::string_view data) {
        std::istringstream in{std::string(data)};
        std::string tag;
        std::lock_guard<std::mutex> guard(mutex);
        if (in >> tag >> session >> sequence >> id >> left >> right && tag == "MW2") changed.notify_all();
    }};
    WheelGeometry geometry{.1, .4};
    SimulatedMotorDriver driver{geometry, 0, isaac.port()};
    DriveManager manager{geometry};

    void SetUp() override {
        measured = bus.subscribe(wheel_odometry, [this](const WheelOdometry& p) {
            std::lock_guard<std::mutex> guard(mutex);
            pose = p;
            changed.notify_all();
        });
        driver.start(bus);
        manager.start(bus);
    }

    template<class Predicate>
    bool waitFor(Predicate predicate) {
        std::unique_lock<std::mutex> lock(mutex);
        return changed.wait_for(lock, 2s, predicate);
    }
};

TEST_F(SimulatedMotorDriverTest, ManualCommandReachesJointsInDegreesPerSecond) {
    isaac.send(driver.port(), "ME1 12 34 .5 0 0");
    ASSERT_TRUE(waitFor([this] { return pose.has_value(); }));
    bus.publish(manual_drive, {DriveSource::Manual, DriveClock::now(), 0, 1, 1});
    ASSERT_TRUE(waitFor([this] { return id == 1; }));
    std::lock_guard<std::mutex> guard(mutex);
    EXPECT_EQ(session, 12);
    EXPECT_EQ(sequence, 34);
    EXPECT_NEAR(left, -114.592, .001);
    EXPECT_NEAR(right, 114.592, .001);
}

TEST_F(SimulatedMotorDriverTest, ReleaseSurvivesReorderedInput) {
    bus.publish(manual_drive, {DriveSource::Manual, DriveClock::now(), .35, 0, 1});
    ASSERT_TRUE(waitFor([this] { return left > 0 && right > 0; }));
    auto now = DriveClock::now();
    bus.publish(manual_drive, {DriveSource::Manual, now, 0, 0, 3});
    ASSERT_TRUE(waitFor([this] { return id == 3; }));
    bus.publish(manual_drive, {DriveSource::Manual, now - 1ms, .35, 0, 2});
    std::unique_lock<std::mutex> lock(mutex);
    EXPECT_FALSE(changed.wait_for(lock, 100ms, [this] { return left != 0 || right != 0; }));
}

TEST_F(SimulatedMotorDriverTest, SilenceBrakesWithoutAnotherInput) {
    bus.publish(manual_drive, {DriveSource::Manual, DriveClock::now(), -.35, 0, 1});
    ASSERT_TRUE(waitFor([this] { return left < 0 && right < 0; }));
    EXPECT_TRUE(waitFor([this] { return id == 0 && left == 0 && right == 0; }));
}

TEST_F(SimulatedMotorDriverTest, StalledWheelsReportNoTravelDespiteCommand) {
    bus.publish(manual_drive, {DriveSource::Manual, DriveClock::now(), .35, 0, 1});
    ASSERT_TRUE(waitFor([this] { return left > 0 && right > 0; }));
    isaac.send(driver.port(), "ME1 1 1 .5 4 4");
    ASSERT_TRUE(waitFor([this] { return pose && pose->sequence == 1; }));
    isaac.send(driver.port(), "ME1 1 2 1 4 4");
    ASSERT_TRUE(waitFor([this] { return pose && pose->sequence == 2; }));
    std::lock_guard<std::mutex> guard(mutex);
    EXPECT_EQ(pose->x_m, 0);
    EXPECT_EQ(pose->forward_mps, 0);
}

TEST_F(SimulatedMotorDriverTest, UncommandedRotationStillPublishesOdometry) {
    isaac.send(driver.port(), "ME1 1 1 0 0 0");
    ASSERT_TRUE(waitFor([this] { return pose.has_value(); }));
    isaac.send(driver.port(), "ME1 1 2 .5 -1 1");
    ASSERT_TRUE(waitFor([this] { return pose && pose->sequence == 2; }));
    std::lock_guard<std::mutex> guard(mutex);
    EXPECT_EQ(pose->x_m, 0);
    EXPECT_DOUBLE_EQ(pose->yaw_rad, .5);
    EXPECT_DOUBLE_EQ(pose->yaw_rad_s, 1);
}

TEST_F(SimulatedMotorDriverTest, InvalidIdsDoNotBlockSubsequentPackets) {
    isaac.send(driver.port(), "ME1 -1 1 0 0 0");
    isaac.send(driver.port(), "ME1 1 1 0 0 0");
    EXPECT_TRUE(waitFor([this] { return pose && pose->session == 1; }));
}

} // namespace milo
