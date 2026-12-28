#include "DriveArbiter.h"
#include <gtest/gtest.h>
#include <limits>

namespace milo {
using namespace std::chrono_literals;

TEST(DriveArbiterTest, IdleAllowsGoalsButManualInputRevokesUntilNextGoal) {
    DriveArbiter arbiter;
    const auto t = DriveClock::now();
    EXPECT_FALSE(arbiter.requestNavigation(t));
    arbiter.accept({DriveSource::Manual, t, 0, 0, 1, true}, t);
    ASSERT_TRUE(arbiter.requestNavigation(t));
    arbiter.accept({DriveSource::Autonomous, t, .2, 0, 2}, t);
    arbiter.accept({DriveSource::Manual, t + 1ms, 0, 0, 3, true}, t + 1ms);
    EXPECT_DOUBLE_EQ(arbiter.select(t + 1ms).forward_mps, .2);
    arbiter.accept({DriveSource::Manual, t + 2ms, -.3, 0, 4}, t + 2ms);
    EXPECT_FALSE(arbiter.requestNavigation(t + 2ms));
    arbiter.accept({DriveSource::Autonomous, t + 3ms, .2, 0, 5}, t + 3ms);
    EXPECT_DOUBLE_EQ(arbiter.select(t + 3ms).forward_mps, -.3);
    arbiter.accept({DriveSource::Manual, t + 4ms, 0, 0, 6, true}, t + 4ms);
    EXPECT_FALSE(arbiter.navigating());
    EXPECT_TRUE(arbiter.requestNavigation(t + 4ms));
    EXPECT_DOUBLE_EQ(arbiter.select(t + 4ms).forward_mps, 0);
}

TEST(DriveArbiterTest, LostViewerStopsEvenFreshNav2Velocity) {
    DriveArbiter arbiter;
    const auto t = DriveClock::now();
    arbiter.accept({DriveSource::Manual, t, 0, 0, 1, true}, t);
    ASSERT_TRUE(arbiter.requestNavigation(t));
    arbiter.accept({DriveSource::Autonomous, t + 199ms, .2, 0, 2}, t + 199ms);
    EXPECT_EQ(arbiter.select(t + 200ms).input_id, 0u);
}

TEST(DriveArbiterTest, DefaultsToManualOnly) {
    DriveArbiter arbiter;
    auto now = DriveClock::now();
    arbiter.accept({DriveSource::Autonomous, now, 1, 0}, now);
    EXPECT_EQ(arbiter.select(now).forward_mps, 0);
}

TEST(DriveArbiterTest, TakeoverBlocksFurtherAutonomyEvenAfterManualExpires) {
    DriveArbiter arbiter(true);
    auto now = DriveClock::now();
    arbiter.accept({DriveSource::Autonomous, now, .2, 0}, now);
    EXPECT_DOUBLE_EQ(arbiter.select(now).forward_mps, .2);
    arbiter.accept({DriveSource::Manual, now, -.2, 0}, now);
    arbiter.accept({DriveSource::Autonomous, now + 1ms, .2, 0}, now + 1ms);
    EXPECT_EQ(arbiter.select(now + 1ms).forward_mps, -.2);
    arbiter.accept({DriveSource::Autonomous, now + 1s, .2, 0}, now + 1s);
    EXPECT_EQ(arbiter.select(now + 1s).forward_mps, 0);
}

TEST(DriveArbiterTest, ManualStopWinsAgainstContinuingAutonomousPublisher) {
    DriveArbiter arbiter(true);
    const auto now = DriveClock::now();
    arbiter.accept({DriveSource::Autonomous, now, .35, .4}, now);
    ASSERT_GT(arbiter.select(now).forward_mps, 0);
    arbiter.accept({DriveSource::Manual, now + 1ms, 0, 0}, now + 1ms);
    for (auto delay : {2ms, 250ms}) {
        arbiter.accept({DriveSource::Autonomous, now + delay, .35, .4}, now + delay);
        EXPECT_DOUBLE_EQ(arbiter.select(now + delay).forward_mps, 0);
        EXPECT_DOUBLE_EQ(arbiter.select(now + delay).yaw_rad_s, 0);
    }
}

TEST(DriveArbiterTest, DelayedMovementCannotUndoStop) {
    DriveArbiter arbiter;
    auto now = DriveClock::now();
    arbiter.accept({DriveSource::Manual, now, 0, 0}, now);
    arbiter.accept({DriveSource::Manual, now - 1ms, 1, 1}, now);
    EXPECT_EQ(arbiter.select(now).forward_mps, 0);
    EXPECT_EQ(arbiter.select(now).yaw_rad_s, 0);
}

TEST(DriveArbiterTest, RejectsFutureCommandAndExpiresAtDeadline) {
    DriveArbiter arbiter;
    auto now = DriveClock::now();
    arbiter.accept({DriveSource::Manual, now + 1ms, .2, 0}, now);
    EXPECT_EQ(arbiter.select(now + 1ms).forward_mps, 0);
    arbiter.accept({DriveSource::Manual, now, -.2, 0}, now);
    EXPECT_EQ(arbiter.select(now + DriveArbiter::timeout - 1ms).forward_mps, -.2);
    EXPECT_EQ(arbiter.select(now + DriveArbiter::timeout).forward_mps, 0);
}

TEST(DriveArbiterTest, ClampsManualTravelAndTurnInBothDirections) {
    for (int sign : {-1, 1}) {
        DriveArbiter arbiter;
        const auto now = DriveClock::now();
        arbiter.accept({DriveSource::Manual, now, sign * 1000., -sign * 1000., 12}, now);
        const auto result = arbiter.select(now);
        EXPECT_DOUBLE_EQ(result.forward_mps, sign * .35);
        EXPECT_DOUBLE_EQ(result.yaw_rad_s, -sign * 1.6);
        EXPECT_EQ(result.input_id, 12u);
    }
}

TEST(DriveArbiterTest, ClampsOnlyTheExcessiveAxisForAutonomousCommands) {
    DriveArbiter arbiter(true);
    const auto now = DriveClock::now();
    arbiter.accept({DriveSource::Autonomous, now, -.2, 10}, now);
    EXPECT_DOUBLE_EQ(arbiter.select(now).forward_mps, -.2);
    EXPECT_DOUBLE_EQ(arbiter.select(now).yaw_rad_s, 1.6);
    arbiter.accept({DriveSource::Autonomous, now + 1ms, -10, .4}, now + 1ms);
    EXPECT_DOUBLE_EQ(arbiter.select(now + 1ms).forward_mps, -.35);
    EXPECT_DOUBLE_EQ(arbiter.select(now + 1ms).yaw_rad_s, .4);
}

TEST(DriveArbiterTest, InvalidVelocityBrakesBothWheels) {
    DriveArbiter arbiter;
    auto now = DriveClock::now();
    arbiter.accept({DriveSource::Manual, now, 1, std::numeric_limits<double>::infinity()}, now);
    EXPECT_EQ(arbiter.select(now).forward_mps, 0);
    EXPECT_EQ(arbiter.select(now).yaw_rad_s, 0);
}
} // namespace milo
