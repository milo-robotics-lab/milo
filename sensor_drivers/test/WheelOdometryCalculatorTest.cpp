#include "WheelOdometryCalculator.h"
#include <gtest/gtest.h>

namespace milo {

TEST(WheelOdometryCalculatorTest, MissingSamplesPreserveSignedDistanceAndAverageVelocity) {
    WheelOdometryCalculator calculator({.1, .4});
    calculator.update(1, 1, 0, 5, 5);
    auto pose = calculator.update(1, 5, .5, 3, 3);
    ASSERT_TRUE(pose);
    EXPECT_DOUBLE_EQ(pose->x_m, -.2);
    EXPECT_DOUBLE_EQ(pose->forward_mps, -.4);
    EXPECT_EQ(pose->y_m, 0);
}

TEST(WheelOdometryCalculatorTest, IntegratesQuarterCircle) {
    WheelOdometryCalculator calculator({.1, .4});
    const auto pi = std::acos(-1.);
    calculator.update(1, 1, 0, 0, 0);
    auto pose = calculator.update(1, 2, 1, 0, 2 * pi);
    ASSERT_TRUE(pose);
    EXPECT_NEAR(pose->x_m, .2, 1e-9);
    EXPECT_NEAR(pose->y_m, .2, 1e-9);
    EXPECT_NEAR(pose->yaw_rad, pi / 2, 1e-9);
    EXPECT_NEAR(pose->yaw_rad_s, pi / 2, 1e-9);
}

TEST(WheelOdometryCalculatorTest, PausedOrReorderedSampleDoesNotChangeBaseline) {
    WheelOdometryCalculator calculator({.1, .4});
    calculator.update(1, 2, 1, 2, 2);
    EXPECT_FALSE(calculator.update(1, 3, 1, 5, 5));
    EXPECT_FALSE(calculator.update(1, 1, 2, 8, 8));
    auto pose = calculator.update(1, 4, 2, 2, 2);
    ASSERT_TRUE(pose);
    EXPECT_EQ(pose->x_m, 0);
}

TEST(WheelOdometryCalculatorTest, NewSessionResetsPoseAndRejectsOldPackets) {
    WheelOdometryCalculator calculator({.1, .4});
    calculator.update(1, 1, 1, 2, 2);
    calculator.update(1, 2, 2, 3, 4);
    auto pose = calculator.update(2, 1, 0, 0, 0);
    ASSERT_TRUE(pose);
    EXPECT_EQ(pose->x_m, 0);
    EXPECT_EQ(pose->yaw_rad, 0);
    EXPECT_FALSE(calculator.update(1, 3, 3, 4, 5));
}

} // namespace milo
