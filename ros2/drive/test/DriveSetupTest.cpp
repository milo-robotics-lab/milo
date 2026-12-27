#include "DriveSetup.h"
#include <gtest/gtest.h>
#include <rosgraph_msgs/msg/clock.hpp>
#include <cmath>
#include <cstdlib>
#include <thread>

namespace milo {
namespace {
using namespace std::chrono_literals;

class DriveSetupTest : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        setenv("ROS_DOMAIN_ID", "97", 1);
        setenv("ROS_AUTOMATIC_DISCOVERY_RANGE", "LOCALHOST", 1);
        rclcpp::init(0, nullptr);
    }
    static void TearDownTestSuite() { rclcpp::shutdown(); }
    DriveCycle cycle;
    rclcpp::Node host{"drive_setup_test"};
    rclcpp::Executor::SharedPtr executor = std::make_shared<rclcpp::executors::SingleThreadedExecutor>();
    std::shared_ptr<controller_manager::ControllerManager> manager;
    rclcpp::Publisher<rosgraph_msgs::msg::Clock>::SharedPtr clock;

    void SetUp() override {
        clock = host.create_publisher<rosgraph_msgs::msg::Clock>("/clock", rclcpp::ClockQoS());
        manager = createDriveManager(executor, host, {.065, .351}, cycle);
        advance(1);
        activateDrive(*manager);
    }

    void TearDown() override {
        if (manager) manager->shutdown_controllers();
    }

    void advance(int seconds) {
        rosgraph_msgs::msg::Clock msg;
        msg.clock.sec = seconds;
        const auto end = DriveClock::now() + 4s;
        while (manager->now().seconds() != seconds && DriveClock::now() < end) {
            clock->publish(msg);
            executor->spin_some();
            std::this_thread::sleep_for(5ms);
        }
        ASSERT_EQ(manager->now().seconds(), seconds);
    }

    void request(int seconds, double forward, double yaw) {
        advance(seconds);
        auto now = DriveClock::now();
        cycle.arbiter.accept({DriveSource::Manual, now, forward, yaw, 1}, now);
        auto dt = rclcpp::Duration::from_seconds(1);
        manager->read(manager->now(), dt);
        ASSERT_EQ(manager->update(manager->now(), dt), controller_interface::return_type::OK);
        manager->write(manager->now(), dt);
    }
};

TEST_F(DriveSetupTest, ManagerActivatesArbiterAndChainsDifferentialDrive) {
    auto controllers = manager->get_loaded_controllers();
    ASSERT_EQ(controllers.size(), 2u);
    for (auto& spec : controllers) {
        EXPECT_EQ(spec.c->get_node()->get_current_state().label(), "active");
        EXPECT_EQ(spec.c->is_in_chained_mode(), spec.info.name == "milo_drive");
    }
}

TEST_F(DriveSetupTest, StraightTravelAtHalfARevolutionPerSecond) {
    const double halfRevolution = std::acos(-1.);
    request(2, .065 * halfRevolution, 0);
    for (double speed : cycle.velocity) EXPECT_NEAR(speed, halfRevolution, 1e-6);
}

TEST_F(DriveSetupTest, ExcessiveForwardRequestIsLimitedBeforeWheelConversion) {
    request(2, 1000, 0);
    for (double speed : cycle.velocity) EXPECT_NEAR(speed, .35 / .065, 1e-6);
}

TEST_F(DriveSetupTest, ReverseTurnsBothWheelsBackwards) {
    request(2, -.35, 0);
    for (double speed : cycle.velocity) EXPECT_NEAR(speed, -.35 / .065, 1e-6);
}

TEST_F(DriveSetupTest, SteeringKeepsBothWheelsRollingInTheRequestedDirection) {
    int seconds = 2;
    for (int travel : {-1, 1}) {
        for (int turn : {-1, 1}) {
            request(seconds++, travel * .35, turn * .4);
            for (double speed : cycle.velocity)
                EXPECT_GT(travel * speed, 40 * 2 * std::acos(-1.) / 60);
            EXPECT_GT(turn * (cycle.velocity[1] - cycle.velocity[0]), 0);
        }
    }
}

TEST_F(DriveSetupTest, RejectsInvalidWheelDimensions) {
    EXPECT_THROW((WheelGeometry{0, .4}.validate()), std::invalid_argument);
    EXPECT_THROW((WheelGeometry{.1, -1}.validate()), std::invalid_argument);
}

TEST_F(DriveSetupTest, RightTurnSlowsRightWheel) {
    request(2, .35, -.4);
    EXPECT_NEAR(cycle.velocity[0], (.35 + .4 * .351 / 2) / .065, 1e-6);
    EXPECT_NEAR(cycle.velocity[1], (.35 - .4 * .351 / 2) / .065, 1e-6);
}

TEST_F(DriveSetupTest, NeutralStopsBothWheelsAfterPivot) {
    request(2, 0, 1.6);
    EXPECT_LT(cycle.velocity[0], 0);
    EXPECT_GT(cycle.velocity[1], 0);
    request(3, 0, 0);
    EXPECT_DOUBLE_EQ(cycle.velocity[0], 0);
    EXPECT_DOUBLE_EQ(cycle.velocity[1], 0);
}

} // namespace
} // namespace milo
