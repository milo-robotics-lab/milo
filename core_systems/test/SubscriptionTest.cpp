#include "Bus.h"
#include "CameraFrame.h"
#include "ComponentInterface.h"
#include "ComponentManager.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <utility>
#include <vector>

namespace {
using namespace std::chrono_literals;
constexpr auto timeout = 3s;

class CameraFake final : public milo::ComponentInterface {
public:
    void start(milo::Bus& bus) override { bus_ = &bus; }
    void stop() noexcept override { bus_ = nullptr; }

    void capture(std::uint64_t sequence) {
        constexpr unsigned width = 64, height = 48, stride = width * 3;
        auto pixels = std::make_shared<const std::vector<std::uint8_t>>(
            stride * height, static_cast<std::uint8_t>(sequence));
        bus_->publish(milo::camera_frames, milo::CameraFrame{
            sequence, std::chrono::steady_clock::now(), "sim_camera",
            width, height, stride, std::move(pixels)});
    }

private:
    milo::Bus* bus_ = nullptr;
};

class FrameRecorderFake final : public milo::ComponentInterface {
public:
    explicit FrameRecorderFake(std::function<void(std::uint64_t)> record)
        : record_(std::move(record)) {}

    void start(milo::Bus& bus) override {
        subscription_ = bus.subscribe(milo::camera_frames, [this](const milo::CameraFrame& frame) {
            record_(frame.sequence);
        });
    }

    void stop() noexcept override { subscription_.close(); }

private:
    std::function<void(std::uint64_t)> record_;
    milo::Subscription subscription_;
};

// The viewer receives every capture in order while the busy tracker skips frame 1.
TEST(SubscriptionTest, BothRecordersReceiveFramesInCaptureOrder) {
    std::vector<std::uint64_t> viewer_frames, tracker_frames;
    std::promise<void> viewer_received[3];
    std::promise<void> tracker_started, release_tracker, tracker_finished;
    auto gate = release_tracker.get_future();
    milo::ComponentManager manager;
    manager.add(std::make_unique<FrameRecorderFake>([&](std::uint64_t frame) {
        viewer_frames.push_back(frame);
        ASSERT_LT(frame, 3u);
        viewer_received[frame].set_value();
    }));
    manager.add(std::make_unique<FrameRecorderFake>([&](std::uint64_t frame) {
        tracker_frames.push_back(frame);
        if (frame == 0) {
            tracker_started.set_value();
            EXPECT_EQ(gate.wait_for(timeout), std::future_status::ready);
        } else if (frame == 2) {
            tracker_finished.set_value();
        }
    }));
    auto camera = std::make_unique<CameraFake>();
    auto& source = *camera;
    manager.add(std::move(camera));
    manager.start();

    source.capture(0);
    ASSERT_EQ(tracker_started.get_future().wait_for(timeout), std::future_status::ready);
    ASSERT_EQ(viewer_received[0].get_future().wait_for(timeout), std::future_status::ready);
    for (unsigned frame : {1u, 2u}) {
        source.capture(frame);
        ASSERT_EQ(viewer_received[frame].get_future().wait_for(timeout), std::future_status::ready);
    }
    release_tracker.set_value();
    ASSERT_EQ(tracker_finished.get_future().wait_for(timeout), std::future_status::ready);
    manager.stop();

    EXPECT_EQ(viewer_frames, (std::vector<std::uint64_t>{0, 1, 2}));
    EXPECT_EQ(tracker_frames, (std::vector<std::uint64_t>{0, 2}));
}

} // namespace
