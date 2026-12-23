#include <gtest/gtest.h>
#include <opencv2/opencv.hpp>

#include "core_systems/Bus.h"
#include "core_systems/CameraFrame.h"
#include "common/logging/LoggerManager.h"
#include "perception/camera/CameraLog.h"
#include "perception/camera/CameraComponent.h"

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <mutex>
#include <string>
#include <system_error>
#include <vector>

namespace {

namespace fs = std::filesystem;
using namespace std::chrono_literals;

struct LogDirectoryCleanup {
    fs::path path;

    ~LogDirectoryCleanup() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

TEST(CameraTest, PublishesMultipleFramesToBus)
{
    constexpr std::size_t TARGET_FRAMES = 5;
    constexpr auto TIMEOUT = 5s;

    // 1. Get test video path
    const char* video_env = std::getenv("MILO_TEST_VIDEO");

    ASSERT_NE(video_env, nullptr)
        << "Set MILO_TEST_VIDEO to your MP4 path";

    const fs::path video_path(video_env);

    ASSERT_TRUE(fs::is_regular_file(video_path))
        << "Video not found: " << video_path;

    // 2. Read expected video metadata
    cv::VideoCapture video(video_path.string());

    ASSERT_TRUE(video.isOpened())
        << "Could not open test video";

    const unsigned expected_width =
        static_cast<unsigned>(
            video.get(cv::CAP_PROP_FRAME_WIDTH)
        );

    const unsigned expected_height =
        static_cast<unsigned>(
            video.get(cv::CAP_PROP_FRAME_HEIGHT)
        );

    ASSERT_GT(expected_width, 0u);
    ASSERT_GT(expected_height, 0u);

    video.release();

    // 3. Create isolated test log directory
    const fs::path test_log_dir =
        fs::temp_directory_path() /
        ("milo-camera-test-" +
         std::to_string(
             std::chrono::steady_clock::now()
                 .time_since_epoch().count()
         ));

    LogDirectoryCleanup cleanup{test_log_dir};

    // 4. Initialize Bus and Logger
    milo::Bus bus;
    milo::LoggerManager logger(test_log_dir);

    logger.set_logger(
        "camera_capture",
        milo::CameraLogConfigs
    );

    logger.set_logger(
        "camera_component",
        milo::CameraLogConfigs
    );

    std::mutex mutex;
    std::condition_variable cv;

    // Store original CameraFrame objects.
    std::vector<milo::CameraFrame> received_frames;

    bool received_enough = false;
    std::string start_error;

    // 5. Subscribe and start camera
    {
        auto subscription = bus.subscribe(
            milo::camera_frames,
            [&](const milo::CameraFrame& frame) {
                {
                    std::lock_guard<std::mutex> lock(mutex);

                    // Copies metadata and shared_ptr,
                    // not the underlying RGB pixel buffer.
                    received_frames.push_back(frame);
                }

                cv.notify_one();
            }
        );

        milo::CameraComponent camera(
            video_path.string(),
            "camera_test",
            logger
        );

        try {
            camera.start(bus);

            std::unique_lock<std::mutex> lock(mutex);

            received_enough = cv.wait_for(
                lock,
                TIMEOUT,
                [&] {
                    return received_frames.size() >= TARGET_FRAMES;
                }
            );

        } catch (const std::exception& e) {
            start_error = e.what();
        }

        // 6. Stop camera before closing subscription
        camera.stop();
        subscription.close();

    } // CameraComponent is destroyed here.

    // 7. Verify startup and timeout
    EXPECT_TRUE(start_error.empty())
        << "Camera failed: " << start_error;

    ASSERT_TRUE(received_enough)
        << "Timed out waiting for "
        << TARGET_FRAMES
        << " camera frames. Received: "
        << received_frames.size();

    ASSERT_GE(received_frames.size(), TARGET_FRAMES);

    // 8. Verify received CameraFrame objects
    for (std::size_t i = 0; i < received_frames.size(); ++i) {
        const auto& frame = received_frames[i];

        EXPECT_EQ(frame.frame_id, "camera_test");

        EXPECT_EQ(frame.width, expected_width);
        EXPECT_EQ(frame.height, expected_height);

        EXPECT_EQ(
            frame.row_stride_bytes,
            expected_width * 3u
        );

        // Check shared pixel buffer.
        ASSERT_NE(frame.rgb8, nullptr);

        EXPECT_EQ(
            frame.rgb8->size(),
            static_cast<std::size_t>(expected_width)
                * expected_height * 3u
        );

        // Verify increasing sequence numbers.
        if (i > 0) {
            const auto& previous = received_frames[i - 1];

            EXPECT_GT(
                frame.sequence,
                previous.sequence
            );

            // Capture timestamps should be monotonic.
            EXPECT_GE(
                frame.captured_at,
                previous.captured_at
            );
        }
    }

    std::cout
        << "Received frames: "
        << received_frames.size()
        << '\n';
}

} // namespace
