#include <gtest/gtest.h>
#include <opencv2/opencv.hpp>

#include "core_systems/Bus.h"
#include "core_systems/CameraFrame.h"
#include "common/logging/LoggerComponent.h"
#include "common/errors/CameraError.h"
#include "perception/camera/CameraComponent.h"

#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>
#include <cstdint>

namespace {

using namespace std::chrono_literals;

TEST(CameraTest, PublishesMultipleFramesToBus)
{
    namespace fs = std::filesystem;

    // Provide MP4 path through environment variable
    const char* video_env = std::getenv("MILO_TEST_VIDEO");

    ASSERT_NE(video_env, nullptr)
        << "Set MILO_TEST_VIDEO to your MP4 path";

    const fs::path video_path(video_env);

    ASSERT_TRUE(fs::is_regular_file(video_path))
        << "Video not found: " << video_path;

    // Check video metadata
    cv::VideoCapture video(video_path.string());

    ASSERT_TRUE(video.isOpened())
        << "Could not open test video";

    const unsigned expected_width =
        static_cast<unsigned>(video.get(cv::CAP_PROP_FRAME_WIDTH));

    const unsigned expected_height =
        static_cast<unsigned>(video.get(cv::CAP_PROP_FRAME_HEIGHT));

    ASSERT_GT(expected_width, 0u);
    ASSERT_GT(expected_height, 0u);

    video.release();

    // Initialize Bus and Logger
    milo::Bus bus;
    milo::LoggerComponent logger;

    logger.start(bus);

    logger.set_logger(
        "camera_capture",
        milo::CameraErrorConfigs
    );

    logger.set_logger(
        "camera_component",
        milo::CameraErrorConfigs
    );

    constexpr std::size_t TARGET_FRAMES = 5;

    struct FrameInfo {
        std::uint64_t sequence;
        std::string frame_id;
        unsigned width;
        unsigned height;
        unsigned stride;
        bool valid_rgb;
        std::size_t pixel_count;
    };

    std::mutex mutex;
    std::condition_variable cv;
    std::vector<FrameInfo> received_frames;

    // Camera must be destroyed before Logger stops
    {
        // Subscribe before starting camera
        auto subscription = bus.subscribe(
            milo::camera_frames,
            [&](const milo::CameraFrame& frame) {

                FrameInfo info{
                    frame.sequence,
                    frame.frame_id,
                    frame.width,
                    frame.height,
                    frame.row_stride_bytes,
                    static_cast<bool>(frame.rgb8),
                    frame.rgb8 ? frame.rgb8->size() : 0
                };

                {
                    std::lock_guard<std::mutex> lock(mutex);
                    received_frames.push_back(std::move(info));
                }

                cv.notify_one();
            }
        );

        milo::CameraComponent camera(
            video_path.string(),
            "camera_test",
            logger
        );

        std::string start_error;

        try {
            camera.start(bus);

            // Wait for multiple frames
            std::unique_lock<std::mutex> lock(mutex);

            cv.wait_for(lock, 5s, [&] {
                return received_frames.size() >= TARGET_FRAMES;
            });

        } catch (const std::exception& e) {
            start_error = e.what();
        }

        // Stop all camera operations
        camera.stop();
        subscription.close();

        EXPECT_TRUE(start_error.empty())
            << "Camera failed: " << start_error;

    } // CameraComponent destructor runs here

    logger.stop();

    // Verify received frames
    ASSERT_GE(received_frames.size(), TARGET_FRAMES)
        << "Not enough frames received";

    for (std::size_t i = 0; i < received_frames.size(); ++i) {
        const auto& frame = received_frames[i];

        EXPECT_EQ(frame.frame_id, "camera_test");
        EXPECT_EQ(frame.width, expected_width);
        EXPECT_EQ(frame.height, expected_height);

        EXPECT_EQ(
            frame.stride,
            expected_width * 3u
        );

        EXPECT_TRUE(frame.valid_rgb);

        EXPECT_EQ(
            frame.pixel_count,
            static_cast<std::size_t>(expected_width)
                * expected_height * 3u
        );

        if (i > 0) {
            EXPECT_GT(
                frame.sequence,
                received_frames[i - 1].sequence
            );
        }
    }

    std::cout
        << "Received frames: "
        << received_frames.size()
        << '\n';
}

} // namespace