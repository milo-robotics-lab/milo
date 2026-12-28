#include "Bus.h"
#include "SdlDriveInput.h"
#include "Ros2Bridge.h"
#include "WheelOdometry.h"
#include <gtest/gtest.h>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <thread>

namespace milo {
using namespace std::chrono_literals;

// Opt-in because this test publishes manual velocity commands and moves Milo
// on the live Isaac stage. Start the ROS drive process and relay without a viewer.
TEST(IsaacSteeringTest, HeldForwardRightMovesTheSimulatedAxleThenStraightens) {
    const char* live = std::getenv("MILO_TEST_ISAAC");
    if (!live || std::string(live) != "1") GTEST_SKIP() << "Requires an active Isaac simulation";
    Bus bus;
    SdlDriveInput input(bus);
    std::mutex mutex;
    auto key = [&](SDL_Scancode code, bool down = true) {
        SDL_Event event{};
        event.type = down ? SDL_KEYDOWN : SDL_KEYUP;
        event.key.keysym.scancode = code;
        input.handle(event, DriveClock::now());
    };
    std::optional<WheelOdometry> pose;
    auto feedback = bus.subscribe(wheel_odometry, [&](const WheelOdometry& sample) {
        std::lock_guard<std::mutex> lock(mutex);
        pose = sample;
    });
    Ros2Bridge bridge;
    bridge.start(bus);
    // Measure each phase on Isaac's clock. Limit the wall wait if feedback stops.
    auto hold = [&](std::chrono::milliseconds duration) -> std::optional<WheelOdometry> {
        const auto deadline = DriveClock::now() + 5s;
        std::optional<double> start;
        while (DriveClock::now() < deadline) {
            input.update(true, DriveClock::now());
            std::this_thread::sleep_for(5ms);
            std::lock_guard<std::mutex> lock(mutex);
            if (!pose) continue;
            if (!start) start = pose->simulation_s;
            if (pose->simulation_s - *start >= std::chrono::duration<double>(duration).count())
                return pose;
        }
        return std::nullopt;
    };
    ASSERT_TRUE(hold(500ms));
    key(SDL_SCANCODE_W);
    const auto straight = hold(200ms);
    ASSERT_TRUE(straight);
    key(SDL_SCANCODE_D);
    const auto start = hold(200ms);
    const auto end = hold(800ms);
    key(SDL_SCANCODE_D, false);
    const auto resumed = hold(250ms);
    key(SDL_SCANCODE_W, false);
    const auto stopped = hold(250ms);
    ASSERT_TRUE(start);
    ASSERT_TRUE(end);
    ASSERT_TRUE(resumed);
    ASSERT_TRUE(stopped);
    ASSERT_EQ(straight->session, stopped->session);
    ASSERT_GT(straight->forward_mps, .1);
    const double distance = std::hypot(end->x_m - start->x_m, end->y_m - start->y_m);
    const double turn = end->yaw_rad - start->yaw_rad;
    const double radius = distance / (2 * std::sin(-turn / 2));
    RecordProperty("chord_m", std::to_string(distance));
    RecordProperty("yaw_change_rad", std::to_string(turn));
    RecordProperty("radius_m", std::to_string(radius));
    EXPECT_GT(distance, .12);
    EXPECT_LT(turn, -.1);
    EXPECT_NEAR(radius, .875, .1);
    EXPECT_GT(resumed->forward_mps, .1);
    EXPECT_NEAR(resumed->yaw_rad_s, 0, .05);
    EXPECT_NEAR(stopped->forward_mps, 0, .02);
    EXPECT_NEAR(stopped->yaw_rad_s, 0, .05);
}

} // namespace milo
