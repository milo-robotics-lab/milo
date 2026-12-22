#include "SdlDriveInput.h"
#include "Bus.h"
#include "DriveManager.h"
#include "SimulatedMotorDriver.h"
#include "WheelSpeedCalculator.h"
#include <condition_variable>
#include <cstdlib>
#include <fstream>
#include <gtest/gtest.h>
#include <optional>
#include <thread>

namespace milo {
using namespace std::chrono_literals;

class SdlDriveInputTest : public ::testing::Test {
protected:
    Bus bus;
    SdlDriveInput input{bus};
    DriveClock::time_point now = DriveClock::now();
    std::mutex mutex;
    std::condition_variable changed;
    std::optional<DriveCommand> latest;
    Subscription subscription = bus.subscribe(manual_drive, [this](const DriveCommand& c) {
        std::lock_guard<std::mutex> lock(mutex);
        latest = c;
        changed.notify_all();
    });

    void key(SDL_Scancode code, bool down = true, bool repeat = false) {
        SDL_Event e{};
        e.type = down ? SDL_KEYDOWN : SDL_KEYUP;
        e.key.keysym.scancode = code;
        e.key.repeat = repeat;
        input.handle(e, now);
    }

    void tick(double forward, double yaw, bool focused = true) {
        input.update(focused, now);
        std::unique_lock<std::mutex> lock(mutex);
        ASSERT_TRUE(changed.wait_for(lock, 1s, [&] { return latest && latest->issued == now; }));
        EXPECT_EQ(latest->source, DriveSource::Manual);
        EXPECT_GT(latest->input_id, 0u);
        EXPECT_DOUBLE_EQ(latest->forward_mps, forward);
        EXPECT_DOUBLE_EQ(latest->yaw_rad_s, yaw);
        now += 25ms;
    }
};

TEST_F(SdlDriveInputTest, HeldWPublishesFreshCommandsAndReleaseBrakes) {
    tick(0, 0);
    key(SDL_SCANCODE_W);
    for (int i = 0; i < 12; ++i) tick(.35, 0);
    key(SDL_SCANCODE_W, false);
    tick(0, 0);
}

TEST_F(SdlDriveInputTest, ArrowsCombineWithWasd) {
    tick(0, 0);
    key(SDL_SCANCODE_DOWN);
    key(SDL_SCANCODE_A);
    tick(-.35, .4);
    key(SDL_SCANCODE_RIGHT);
    tick(-.35, 0);
}

TEST_F(SdlDriveInputTest, QuickForwardRightChordSurvivesBothReleasesInOnePoll) {
    tick(0, 0);
    key(SDL_SCANCODE_W);
    key(SDL_SCANCODE_D);
    key(SDL_SCANCODE_D, false);
    key(SDL_SCANCODE_W, false);
    tick(.35, -.4);
    EXPECT_EQ(input.direction(), "W+D");
    ASSERT_TRUE(latest);
    const auto wheels = WheelSpeedCalculator({.065, .351}).calculate(*latest, now);
    EXPECT_NEAR(wheels.left_rpm * 6, 370.395, .001);
    EXPECT_NEAR(wheels.right_rpm * 6, 246.636, .001);
    now += 100ms;
    tick(0, 0);
}

TEST_F(SdlDriveInputTest, StaggeredTapsExpireIndependently) {
    tick(0, 0);
    key(SDL_SCANCODE_LEFT);
    key(SDL_SCANCODE_LEFT, false);
    tick(0, 1.6);
    key(SDL_SCANCODE_UP);
    key(SDL_SCANCODE_UP, false);
    tick(.35, .4);
    now += 50ms;
    tick(.35, 0);
    tick(0, 0);
}

TEST_F(SdlDriveInputTest, ReleasingDWhileHoldingWResumesStraightTravel) {
    tick(0, 0);
    key(SDL_SCANCODE_W);
    tick(.35, 0);
    key(SDL_SCANCODE_D);
    for (int i = 0; i < 12; ++i) tick(.35, -.4);
    key(SDL_SCANCODE_D, false);
    tick(.35, 0);
    EXPECT_EQ(input.direction(), "W");
    key(SDL_SCANCODE_W, false);
    tick(0, 0);
}

TEST_F(SdlDriveInputTest, ReleasingWWhileHoldingDContinuesRightTurn) {
    tick(0, 0);
    key(SDL_SCANCODE_D);
    key(SDL_SCANCODE_W);
    tick(.35, -.4);
    now += 100ms;
    key(SDL_SCANCODE_W, false);
    tick(0, -1.6);
    key(SDL_SCANCODE_D, false);
    tick(0, 0);
}

TEST_F(SdlDriveInputTest, SustainedSteeringKeepsBothWheelsRollingAndPreservesSpeed) {
    tick(0, 0);
    const WheelSpeedCalculator calculator({.065, .351});
    for (auto travel : {SDL_SCANCODE_W, SDL_SCANCODE_S}) {
        key(travel);
        const int sign = travel == SDL_SCANCODE_W ? 1 : -1;
        for (auto steer : {SDL_SCANCODE_D, SDL_SCANCODE_A}) {
            key(steer);
            const int yawSign = steer == SDL_SCANCODE_D ? -1 : 1;
            for (int i = 0; i < 48; ++i) {
                key(steer, true, true);
                tick(sign * .35, yawSign * .4);
                ASSERT_TRUE(latest);
                const auto wheels = calculator.calculate(*latest, now);
                EXPECT_GT(sign * wheels.left_rpm, 40);
                EXPECT_GT(sign * wheels.right_rpm, 40);
                EXPECT_GT(yawSign * (wheels.right_rpm - wheels.left_rpm), 0);
            }
            key(steer, false);
            tick(sign * .35, 0);
        }
        key(travel, false);
        tick(0, 0);
    }
}

TEST_F(SdlDriveInputTest, TapSurvivesOnePollThenExpires) {
    tick(0, 0);
    key(SDL_SCANCODE_RIGHT);
    key(SDL_SCANCODE_RIGHT, false);
    tick(0, -1.6);
    now += 100ms;
    tick(0, 0);
}

TEST_F(SdlDriveInputTest, LosingFocusBrakesAndIgnoresRepeatsUntilFreshPress) {
    tick(0, 0);
    key(SDL_SCANCODE_UP);
    tick(.35, 0);
    tick(0, 0, false);
    key(SDL_SCANCODE_S);
    tick(0, 0, false);
    tick(0, 0);
    key(SDL_SCANCODE_UP, true, true);
    tick(0, 0);
    key(SDL_SCANCODE_UP, false);
    key(SDL_SCANCODE_S);
    tick(-.35, 0);
}

TEST_F(SdlDriveInputTest, SpaceCancelsMotionAndPendingTap) {
    tick(0, 0);
    key(SDL_SCANCODE_W);
    key(SDL_SCANCODE_D);
    tick(.35, -.4);
    key(SDL_SCANCODE_SPACE);
    tick(0, 0);
    key(SDL_SCANCODE_SPACE, false);
    tick(0, 0);
}

TEST_F(SdlDriveInputTest, FocusLossAndRegainInSamePollDoesNotResume) {
    tick(0, 0);
    key(SDL_SCANCODE_W);
    tick(.35, 0);
    SDL_Event e{};
    e.type = SDL_WINDOWEVENT;
    e.window.event = SDL_WINDOWEVENT_FOCUS_LOST;
    input.handle(e, now);
    e.window.event = SDL_WINDOWEVENT_FOCUS_GAINED;
    input.handle(e, now);
    tick(0, 0);
    tick(0, 0);
}

// Opt-in because this test takes over the viewer's motor port and moves Milo
// on the live Isaac stage. Use the relay without a competing viewer.
TEST_F(SdlDriveInputTest, HeldForwardRightMovesTheSimulatedAxleThenStraightens) {
    const char* live = std::getenv("MILO_TEST_ISAAC");
    if (!live || std::string(live) != "1") GTEST_SKIP() << "Requires an active Isaac simulation";
    WheelGeometry geometry{};
    ASSERT_TRUE(std::ifstream("build/simulation/WheelGeometry.txt") >> geometry.radius_m >> geometry.track_m);
    std::optional<WheelOdometry> pose;
    auto feedback = bus.subscribe(wheel_odometry, [&](const WheelOdometry& sample) {
        std::lock_guard<std::mutex> lock(mutex);
        pose = sample;
    });
    SimulatedMotorDriver driver(geometry);
    DriveManager manager(geometry);
    driver.start(bus);
    manager.start(bus);
    auto hold = [&](std::chrono::milliseconds duration) {
        const auto end = DriveClock::now() + duration;
        do {
            now = DriveClock::now();
            input.update(true, now);
            std::this_thread::sleep_for(5ms);
        } while (DriveClock::now() < end);
        std::lock_guard<std::mutex> lock(mutex);
        return pose;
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
