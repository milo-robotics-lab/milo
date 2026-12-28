#include "SdlDriveInput.h"
#include "Bus.h"
#include <condition_variable>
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

TEST_F(SdlDriveInputTest, ShortSpaceTapOverridesIdleHeartbeat) {
    tick(0, 0);
    EXPECT_TRUE(latest->idle);
    key(SDL_SCANCODE_SPACE);
    key(SDL_SCANCODE_SPACE, false);
    tick(0, 0);
    EXPECT_FALSE(latest->idle);
    tick(0, 0);
    EXPECT_TRUE(latest->idle);
}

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

TEST_F(SdlDriveInputTest, SustainedSteeringPreservesLinearAndAngularSpeed) {
    tick(0, 0);
    for (auto travel : {SDL_SCANCODE_W, SDL_SCANCODE_S}) {
        key(travel);
        const int sign = travel == SDL_SCANCODE_W ? 1 : -1;
        for (auto steer : {SDL_SCANCODE_D, SDL_SCANCODE_A}) {
            key(steer);
            const int yawSign = steer == SDL_SCANCODE_D ? -1 : 1;
            for (int i = 0; i < 48; ++i) {
                key(steer, true, true);
                tick(sign * .35, yawSign * .4);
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

} // namespace milo
