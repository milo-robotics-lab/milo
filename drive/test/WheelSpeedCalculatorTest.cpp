#include "WheelSpeedCalculator.h"
#include <gtest/gtest.h>

namespace milo {
namespace {
const WheelSpeedCalculator calculator({0.1, 0.4});
const double pi = std::acos(-1.);
}

TEST(WheelSpeedCalculatorTest, StraightAtOneRevolutionPerSecond) {
    const auto wheels = calculator.calculate({DriveSource::Manual, {}, .2 * pi, 0}, {});
    EXPECT_DOUBLE_EQ(wheels.left_rpm, 60);
    EXPECT_DOUBLE_EQ(wheels.right_rpm, 60);
}

TEST(WheelSpeedCalculatorTest, NegativeSpeedReversesBothWheels) {
    const auto wheels = calculator.calculate({DriveSource::Manual, {}, -.2 * pi, 0}, {});
    EXPECT_DOUBLE_EQ(wheels.left_rpm, -60);
    EXPECT_DOUBLE_EQ(wheels.right_rpm, -60);
}

TEST(WheelSpeedCalculatorTest, PositiveYawTurnsInPlaceToLeft) {
    const auto wheels = calculator.calculate({DriveSource::Manual, {}, 0, pi}, {});
    EXPECT_DOUBLE_EQ(wheels.left_rpm, -60);
    EXPECT_DOUBLE_EQ(wheels.right_rpm, 60);
}

TEST(WheelSpeedCalculatorTest, StopHasZeroRpm) {
    const auto wheels = calculator.calculate({DriveSource::Manual, {}, 0, 0}, {});
    EXPECT_EQ(wheels.left_rpm, 0);
    EXPECT_EQ(wheels.right_rpm, 0);
}

TEST(WheelSpeedCalculatorTest, RejectsInvalidGeometry) {
    EXPECT_THROW(WheelSpeedCalculator({0, 0.4}), std::invalid_argument);
    EXPECT_THROW(WheelSpeedCalculator({0.1, -1}), std::invalid_argument);
}

} // namespace milo
