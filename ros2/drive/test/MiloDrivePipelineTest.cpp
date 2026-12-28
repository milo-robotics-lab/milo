#include "Bus.h"
#include "RosRuntime.h"
#include "Ros2Bridge.h"
#include "WheelOdometry.h"
#include <gtest/gtest.h>
#include <iomanip>
#include <sstream>
#include <cstdlib>
#include <thread>

namespace milo {
namespace {
using namespace std::chrono_literals;

class MiloDrivePipelineTest : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        // Keep test velocity commands off the viewer's default ROS domain.
        setenv("ROS_DOMAIN_ID", "97", 1);
        setenv("ROS_AUTOMATIC_DISCOVERY_RANGE", "LOCALHOST", 1);
        rclcpp::init(0, nullptr);
    }
    static void TearDownTestSuite() { rclcpp::shutdown(); }

    Bus bus;
    std::mutex mutex;
    WheelOdometry pose{};
    int64_t session = 1, sequence = 0, reply = -1, input = -1;
    double left = 0, right = 0;
    Subscription feedback = bus.subscribe(wheel_odometry, [this](const WheelOdometry& p) {
        std::lock_guard<std::mutex> lock(mutex);
        pose = p;
    });
    LoopbackSocket wheels{0, [this](std::string_view packet) {
        std::istringstream in{std::string(packet)};
        std::string tag;
        int64_t id;
        std::lock_guard<std::mutex> lock(mutex);
        in >> tag >> id >> reply >> input >> left >> right;
    }};
    std::shared_ptr<IsaacDrive> drive;
    rclcpp::Executor::SharedPtr executor = std::make_shared<rclcpp::executors::SingleThreadedExecutor>();
    std::unique_ptr<RosRuntime> runtime;
    Ros2Bridge bridge;

    void SetUp() override {
        drive = std::make_shared<IsaacDrive>(0, wheels.port());
        runtime = std::make_unique<RosRuntime>(executor, WheelGeometry{.065, .351}, drive);
        bridge.start(bus);
        ASSERT_TRUE(until([&] { return input > 0 && pose.sequence > 0; }, 0, 0));
    }

    template<class Predicate>
    bool until(Predicate ready, double angle, std::optional<double> velocity,
               std::chrono::milliseconds age = 0ms, std::optional<double> rightAngle = {}) {
        auto deadline = DriveClock::now() + 6s;
        while (DriveClock::now() < deadline) {
            if (velocity) bus.publish(manual_drive,
                {DriveSource::Manual, DriveClock::now() - age, *velocity, 0, 1});
            ++sequence;
            std::ostringstream packet;
            packet << std::setprecision(16) << "ME1 " << session << ' ' << sequence << ' ' << sequence * .02
                   << ' ' << angle << ' ' << rightAngle.value_or(angle);
            wheels.send(drive->feedbackPort(), packet.str());
            for (int i = 0; i < 10; ++i) {
                executor->spin_some();
                std::this_thread::sleep_for(2ms);
            }
            std::lock_guard<std::mutex> lock(mutex);
            if (ready()) return true;
        }
        return false;
    }
};

TEST_F(MiloDrivePipelineTest, SendsDegreesPerSecondButOnlyEncoderMotionChangesPose) {
    ASSERT_TRUE(until([&] { return left > 0 && right > 0; }, 0, .35));
    {
        std::lock_guard<std::mutex> lock(mutex);
        EXPECT_NEAR(left, .35 / .065 * 180 / std::acos(-1.), .001);
        EXPECT_DOUBLE_EQ(left, right);
        EXPECT_NEAR(pose.x_m, 0, 1e-6);
        EXPECT_GT(reply, 0);
    }
    ASSERT_TRUE(until([&] { return pose.x_m > .06 && left == 0 && input > 0; }, 1, 0));
    std::lock_guard<std::mutex> lock(mutex);
    EXPECT_NEAR(pose.x_m, .065, 1e-6);
    EXPECT_NEAR(pose.y_m, 0, 1e-6);
}

TEST_F(MiloDrivePipelineTest, SilenceStopsBothWheels) {
    ASSERT_TRUE(until([&] { return left > 0 && right > 0; }, 0, .35));
    EXPECT_TRUE(until([&] { return input == 0 && left == 0 && right == 0; }, 0, std::nullopt));
}

TEST_F(MiloDrivePipelineTest, UncommandedRotationIsMeasured) {
    ASSERT_TRUE(until([&] { return pose.yaw_rad > .3; }, -1, std::nullopt, 0ms, 1));
    std::lock_guard<std::mutex> lock(mutex);
    EXPECT_NEAR(pose.yaw_rad, 2 * .065 / .351, 1e-6);
    EXPECT_NEAR(pose.x_m, 0, 1e-6);
    EXPECT_NEAR(pose.y_m, 0, 1e-6);
}

TEST_F(MiloDrivePipelineTest, QuarterTurnAroundStationaryLeftWheel) {
    const double quarterTurn = std::acos(-1.) / 2;
    ASSERT_TRUE(until([&] { return pose.yaw_rad > 1; }, 0, 0, 0ms, quarterTurn * .351 / .065));
    std::lock_guard<std::mutex> lock(mutex);
    EXPECT_NEAR(pose.x_m, .351 / 2, 1e-6);
    EXPECT_NEAR(pose.y_m, .351 / 2, 1e-6);
    EXPECT_NEAR(pose.yaw_rad, quarterTurn, 1e-6);
}

TEST_F(MiloDrivePipelineTest, MissingSamplesPreserveReverseDistance) {
    sequence += 4;
    ASSERT_TRUE(until([&] { return pose.x_m < -.1; }, -2, 0));
    std::lock_guard<std::mutex> lock(mutex);
    EXPECT_NEAR(pose.x_m, -.13, 1e-6);
}

TEST_F(MiloDrivePipelineTest, InvalidAndReorderedSamplesDoNotChangeTheEncoderBaseline) {
    wheels.send(drive->feedbackPort(), "ME1 -1 500 10 8 8");
    wheels.send(drive->feedbackPort(), "ME1 1 1 10 8 8");
    wheels.send(drive->feedbackPort(), "ME1 1 500 .02 8 8");
    ASSERT_TRUE(until([&] { return pose.x_m > .06 && reply >= sequence - 1; }, 1, .35));
    std::lock_guard<std::mutex> lock(mutex);
    EXPECT_NEAR(pose.x_m, .065, 1e-6);
}

TEST_F(MiloDrivePipelineTest, StaleInputCannotExtendMotion) {
    ASSERT_TRUE(until([&] { return left > 0; }, 0, .35));
    EXPECT_TRUE(until([&] { return input == 0 && left == 0 && right == 0; }, 0, .35, 1s));
}

TEST_F(MiloDrivePipelineTest, NewSessionResetsPoseAndDiscardsHeldCommand) {
    ASSERT_TRUE(until([&] { return left > 0 && pose.x_m > .06; }, 1, .35));
    ++session;
    sequence = 0;
    ASSERT_TRUE(until([&] { return input == 0 && pose.x_m == 0; }, 3, std::nullopt));
    EXPECT_TRUE(until([&] { return input > 0 && left > 0 && right > 0; }, 3, .35));
}
} // namespace
} // namespace milo
