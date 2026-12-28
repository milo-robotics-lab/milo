#include <gtest/gtest.h>
#include <opencv2/opencv.hpp>

#include "core_systems/Bus.h"
#include "core_systems/CameraFrame.h"
#include "common/logging/LoggerManager.h"
#include "perception/camera/types/CameraLog.h"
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

#include <algorithm>
#include <cctype>
#include <fstream>
#include <thread>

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


TEST(CameraTest, VideoEndDoesNotSpamErrors)
{
    using namespace std::chrono_literals;

    const char* video_env = std::getenv("MILO_TEST_VIDEO");
    ASSERT_NE(video_env, nullptr);

    const fs::path video_path(video_env);
    ASSERT_TRUE(fs::is_regular_file(video_path));

    // 1. Count all frames in the video
    cv::VideoCapture video(video_path.string());
    ASSERT_TRUE(video.isOpened());

    std::size_t expected_frames = 0;
    cv::Mat image;

    while (video.read(image)) {
        ++expected_frames;
    }

    video.release();
    ASSERT_GT(expected_frames, 0u);

    // 2. Create a separate log directory
    const fs::path log_dir =
        fs::temp_directory_path() /
        ("milo-camera-eof-" +
         std::to_string(
             std::chrono::steady_clock::now()
                 .time_since_epoch().count()
         ));

    LogDirectoryCleanup cleanup{log_dir};

    milo::Bus bus;
    milo::LoggerManager logger(log_dir);

    logger.set_logger(
        "camera_capture", milo::CameraLogConfigs);
    logger.set_logger(
        "camera_component", milo::CameraLogConfigs);

    std::mutex mutex;
    std::condition_variable cv;
    std::size_t received_frames = 0;

    // 3. Subscribe to camera frames
    auto subscription = bus.subscribe(
        milo::camera_frames,
        [&](const milo::CameraFrame&) {
            {
                std::lock_guard<std::mutex> lock(mutex);
                ++received_frames;
            }
            cv.notify_one();
        }
    );

    milo::CameraComponent camera(
        video_path.string(),
        "camera_test",
        logger
    );

    // 4. Wait until all frames have been received
    const auto timeout = std::chrono::seconds(120);
    bool all_received = false;

    try {
        camera.start(bus);

        std::unique_lock<std::mutex> lock(mutex);

        all_received = cv.wait_for(
            lock,
            timeout,
            [&] {
                return received_frames >= expected_frames;
            }
        );

    } catch (...) {
        camera.stop();
        subscription.close();
        throw;
    }

    // 5. Let the camera run beyond video EOF
    if (all_received) {
        std::this_thread::sleep_for(1500ms);
    }

    camera.stop();
    subscription.close();

    std::size_t final_count;
    {
        std::lock_guard<std::mutex> lock(mutex);
        final_count = received_frames;
    }

    EXPECT_TRUE(all_received);
    EXPECT_EQ(final_count, expected_frames);

    // 6. Count ERROR and WARNING messages in log files
    std::size_t error_count = 0;
    std::size_t warning_count = 0;
    std::size_t log_files = 0;

    if (fs::exists(log_dir)) {
        for (const auto& entry :
             fs::recursive_directory_iterator(log_dir)) {

            if (!entry.is_regular_file())
                continue;

            ++log_files;
            std::ifstream file(entry.path());
            std::string line;

            while (std::getline(file, line)) {
                std::transform(
                    line.begin(), line.end(), line.begin(),
                    [](unsigned char c) {
                        return static_cast<char>(std::tolower(c));
                    }
                );

                if (line.find("error") != std::string::npos)
                    ++error_count;

                if (line.find("warn") != std::string::npos)
                    ++warning_count;
            }
        }
    }

    std::cout
        << "Expected frames: " << expected_frames << '\n'
        << "Received frames: " << final_count << '\n'
        << "Log files: " << log_files << '\n'
        << "Errors: " << error_count << '\n'
        << "Warnings: " << warning_count << '\n';

    // Fail if logs are not available for inspection
    ASSERT_GT(log_files, 0u)
        << "No log files found; cannot verify error spam";

    // Allow a few legitimate diagnostic messages
    EXPECT_LE(error_count, 3u)
        << "Too many camera errors";

    EXPECT_LE(warning_count, 3u)
        << "Too many camera warnings";
}


} // namespace