#include "DriveCommandArbiter.h"
#include <gtest/gtest.h>
#include <limits>

namespace milo {
using namespace std::chrono_literals;

TEST(DriveCommandArbiterTest, DefaultsToManualOnly) {
    DriveCommandArbiter arbiter;
    auto now = DriveClock::now();
    arbiter.accept({DriveSource::Autonomous, now, 1, 0}, now);
    EXPECT_EQ(arbiter.select(now).forward_mps, 0);
}

TEST(DriveCommandArbiterTest, TakeoverBlocksFurtherAutonomyEvenAfterManualExpires) {
    DriveCommandArbiter arbiter(true);
    auto now = DriveClock::now();
    arbiter.accept({DriveSource::Autonomous, now, 1, 0}, now);
    EXPECT_EQ(arbiter.select(now).forward_mps, 1);
    arbiter.accept({DriveSource::Manual, now, -1, 0}, now);
    arbiter.accept({DriveSource::Autonomous, now + 1ms, 1, 0}, now + 1ms);
    EXPECT_EQ(arbiter.select(now + 1ms).forward_mps, -1);
    arbiter.accept({DriveSource::Autonomous, now + 1s, 1, 0}, now + 1s);
    EXPECT_EQ(arbiter.select(now + 1s).forward_mps, 0);
}

TEST(DriveCommandArbiterTest, DelayedMovementCannotUndoStop) {
    DriveCommandArbiter arbiter;
    auto now = DriveClock::now();
    arbiter.accept({DriveSource::Manual, now, 0, 0}, now);
    arbiter.accept({DriveSource::Manual, now - 1ms, 1, 1}, now);
    EXPECT_EQ(arbiter.select(now).forward_mps, 0);
    EXPECT_EQ(arbiter.select(now).yaw_rad_s, 0);
}

TEST(DriveCommandArbiterTest, RejectsFutureCommandAndExpiresAtDeadline) {
    DriveCommandArbiter arbiter;
    auto now = DriveClock::now();
    arbiter.accept({DriveSource::Manual, now + 1ms, 1, 0}, now);
    EXPECT_EQ(arbiter.select(now + 1ms).forward_mps, 0);
    arbiter.accept({DriveSource::Manual, now, -1, 0}, now);
    EXPECT_EQ(arbiter.select(now + DriveCommandArbiter::timeout - 1ms).forward_mps, -1);
    EXPECT_EQ(arbiter.select(now + DriveCommandArbiter::timeout).forward_mps, 0);
}

TEST(DriveCommandArbiterTest, InvalidVelocityBrakesBothWheels) {
    DriveCommandArbiter arbiter;
    auto now = DriveClock::now();
    arbiter.accept({DriveSource::Manual, now, 1, std::numeric_limits<double>::infinity()}, now);
    EXPECT_EQ(arbiter.select(now).forward_mps, 0);
    EXPECT_EQ(arbiter.select(now).yaw_rad_s, 0);
}
} // namespace milo
