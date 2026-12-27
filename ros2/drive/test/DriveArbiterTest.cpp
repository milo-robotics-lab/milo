#include "DriveArbiter.h"
#include <gtest/gtest.h>
#include <limits>

namespace milo {
using namespace std::chrono_literals;

TEST(DriveArbiterTest, DefaultsToManualOnly) {
    DriveArbiter arbiter;
    auto now = DriveClock::now();
    arbiter.accept({DriveSource::Autonomous, now, 1, 0}, now);
    EXPECT_EQ(arbiter.select(now).forward_mps, 0);
}

TEST(DriveArbiterTest, TakeoverBlocksFurtherAutonomyEvenAfterManualExpires) {
    DriveArbiter arbiter(true);
    auto now = DriveClock::now();
    arbiter.accept({DriveSource::Autonomous, now, 1, 0}, now);
    EXPECT_EQ(arbiter.select(now).forward_mps, 1);
    arbiter.accept({DriveSource::Manual, now, -1, 0}, now);
    arbiter.accept({DriveSource::Autonomous, now + 1ms, 1, 0}, now + 1ms);
    EXPECT_EQ(arbiter.select(now + 1ms).forward_mps, -1);
    arbiter.accept({DriveSource::Autonomous, now + 1s, 1, 0}, now + 1s);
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
    arbiter.accept({DriveSource::Manual, now + 1ms, 1, 0}, now);
    EXPECT_EQ(arbiter.select(now + 1ms).forward_mps, 0);
    arbiter.accept({DriveSource::Manual, now, -1, 0}, now);
    EXPECT_EQ(arbiter.select(now + DriveArbiter::timeout - 1ms).forward_mps, -1);
    EXPECT_EQ(arbiter.select(now + DriveArbiter::timeout).forward_mps, 0);
}

TEST(DriveArbiterTest, InvalidVelocityBrakesBothWheels) {
    DriveArbiter arbiter;
    auto now = DriveClock::now();
    arbiter.accept({DriveSource::Manual, now, 1, std::numeric_limits<double>::infinity()}, now);
    EXPECT_EQ(arbiter.select(now).forward_mps, 0);
    EXPECT_EQ(arbiter.select(now).yaw_rad_s, 0);
}
} // namespace milo
