#include "Bus.h"

#include <gtest/gtest.h>

#include <chrono>
#include <future>
#include <vector>

namespace {
using namespace std::chrono_literals;
constexpr auto timeout = 3s;
constexpr milo::Topic<int> frames{"frames"};

// The fast subscriber receives a new frame while the slow handler is busy.
TEST(BusTest, SlowSubscriberDoesNotBlockOtherSubscribers) {
    milo::Bus bus;
    std::vector<int> slow_frames, fast_frames;
    std::promise<void> entered, release, slow_finished, fast_first, fast_finished;
    auto gate = release.get_future();
    auto slow = bus.subscribe(frames, [&](int frame) {
        slow_frames.push_back(frame);
        if (frame == 1) {
            entered.set_value();
            EXPECT_EQ(gate.wait_for(timeout), std::future_status::ready);
        } else if (frame == 2) {
            slow_finished.set_value();
        }
    });
    auto fast = bus.subscribe(frames, [&](int frame) {
        fast_frames.push_back(frame);
        if (frame == 1) fast_first.set_value();
        if (frame == 2) fast_finished.set_value();
    });

    bus.publish(frames, 1);
    ASSERT_EQ(entered.get_future().wait_for(timeout), std::future_status::ready);
    ASSERT_EQ(fast_first.get_future().wait_for(timeout), std::future_status::ready);
    bus.publish(frames, 2);
    EXPECT_EQ(fast_finished.get_future().wait_for(timeout), std::future_status::ready);
    release.set_value();
    ASSERT_EQ(slow_finished.get_future().wait_for(timeout), std::future_status::ready);
    slow.close();
    fast.close();
    EXPECT_EQ(slow_frames, (std::vector<int>{1, 2}));
    EXPECT_EQ(fast_frames, (std::vector<int>{1, 2}));
}

// While frame 1 is being processed, frame 3 replaces frame 2 in the pending slot.
TEST(BusTest, BusySubscriberKeepsLatestPendingFrame) {
    milo::Bus bus;
    std::vector<int> received;
    std::promise<void> entered, release, delivered;
    auto gate = release.get_future();
    auto sub = bus.subscribe(frames, [&](int frame) {
        received.push_back(frame);
        if (frame == 1) {
            entered.set_value();
            EXPECT_EQ(gate.wait_for(timeout), std::future_status::ready);
        } else if (frame == 3) {
            delivered.set_value();
        }
    });

    bus.publish(frames, 1);
    ASSERT_EQ(entered.get_future().wait_for(timeout), std::future_status::ready);
    bus.publish(frames, 2);
    bus.publish(frames, 3);
    release.set_value();
    ASSERT_EQ(delivered.get_future().wait_for(timeout), std::future_status::ready);
    sub.close();
    EXPECT_EQ(received, (std::vector<int>{1, 3}));
}

// Each registration sees only frames published during its own lifetime.
TEST(BusTest, ResubscribingReceivesFutureFrames) {
    milo::Bus bus;
    std::vector<int> original_frames, resumed_frames;
    std::promise<void> first_delivery, second_delivery, resumed_first, resumed_second;
    auto sub = bus.subscribe(frames, [&](int frame) {
        original_frames.push_back(frame);
        if (frame == 1) first_delivery.set_value();
        if (frame == 2) second_delivery.set_value();
    });

    bus.publish(frames, 1);
    ASSERT_EQ(first_delivery.get_future().wait_for(timeout), std::future_status::ready);
    bus.publish(frames, 2);
    ASSERT_EQ(second_delivery.get_future().wait_for(timeout), std::future_status::ready);
    sub.close();
    bus.publish(frames, 3);
    sub = bus.subscribe(frames, [&](int frame) {
        resumed_frames.push_back(frame);
        if (frame == 4) resumed_first.set_value();
        if (frame == 5) resumed_second.set_value();
    });
    bus.publish(frames, 4);
    ASSERT_EQ(resumed_first.get_future().wait_for(timeout), std::future_status::ready);
    bus.publish(frames, 5);
    ASSERT_EQ(resumed_second.get_future().wait_for(timeout), std::future_status::ready);
    sub.close();
    EXPECT_EQ(original_frames, (std::vector<int>{1, 2}));
    EXPECT_EQ(resumed_frames, (std::vector<int>{4, 5}));
}

} // namespace
