
#include <gtest/gtest.h>

#include "common/logging/LoggerManager.h"
#include "common/errors/ErrorConfig.h"
#include "common/errors/ErrorNotifier.h"
#include "core_systems/Bus.h"

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

enum class CameraError {
    Disconnected,
    Timeout
};

enum class DetectionError {
    ModelLoadFailed
};

class LoggerTest : public ::testing::Test {
protected:
    fs::path log_dir = "build/logger-test-logs";

    milo::Bus bus;
    milo::ErrorNotifier notifier{bus};

    void SetUp() override {
        fs::remove_all(log_dir);
        fs::create_directories(log_dir);
    }

    void TearDown() override {
        fs::remove_all(log_dir);
    }

    std::string read_log(const std::string& name) {
        std::ifstream file(log_dir / (name + ".log"));

        if (!file) {
            return "";
        }

        return std::string(
            std::istreambuf_iterator<char>(file),
            std::istreambuf_iterator<char>()
        );
    }

    std::unique_ptr<milo::LoggerManager> create_manager() {
        return std::make_unique<milo::LoggerManager>(
            log_dir, notifier
        );
    }
};

// Test 1: Report writes error to file
TEST_F(LoggerTest, ReportWritesError) {
    auto manager = create_manager();

    milo::ErrorConfigMap configs = {
        {CameraError::Disconnected,
         {spdlog::level::err, "Camera disconnected", false}}
    };

    manager->set_logger("camera", configs);
    manager->report("camera", CameraError::Disconnected);
    manager->get_logger_entry("camera").logger->flush();

    EXPECT_NE(
        read_log("camera").find("Camera disconnected"),
        std::string::npos
    );
}

// Test 2: Independent logger configurations
TEST_F(LoggerTest, IndependentLoggerConfigurations) {
    auto manager = create_manager();

    milo::ErrorConfigMap camera_configs = {
        {CameraError::Disconnected,
         {spdlog::level::err, "Camera error", false}}
    };

    milo::ErrorConfigMap detection_configs = {
        {DetectionError::ModelLoadFailed,
         {spdlog::level::critical, "Model load failed", false}}
    };

    manager->set_logger("camera", camera_configs);
    manager->set_logger("detection", detection_configs);

    manager->report("camera", CameraError::Disconnected);
    manager->report("detection", DetectionError::ModelLoadFailed);

    manager->get_logger_entry("camera").logger->flush();
    manager->get_logger_entry("detection").logger->flush();

    EXPECT_NE(read_log("camera").find("Camera error"),
              std::string::npos);

    EXPECT_EQ(read_log("camera").find("Model load failed"),
              std::string::npos);

    EXPECT_NE(read_log("detection").find("Model load failed"),
              std::string::npos);
}

// Test 3: Duplicate logger rejected
TEST_F(LoggerTest, DuplicateLoggerThrows) {
    auto manager = create_manager();

    manager->set_logger("camera", {});

    EXPECT_THROW(
        manager->set_logger("camera", {}),
        std::invalid_argument
    );
}

// Test 4: Unknown logger rejected
TEST_F(LoggerTest, UnknownLoggerThrows) {
    auto manager = create_manager();

    EXPECT_THROW(
        manager->get_logger_entry("unknown"),
        std::invalid_argument
    );
}

// Test 5: Unknown error code rejected
TEST_F(LoggerTest, UnknownErrorCodeThrows) {
    auto manager = create_manager();

    milo::ErrorConfigMap configs = {
        {CameraError::Disconnected,
         {spdlog::level::err, "Disconnected", false}}
    };

    manager->set_logger("camera", configs);

    EXPECT_THROW(
        manager->report("camera", CameraError::Timeout),
        std::invalid_argument
    );
}

// Test 6: Log rotation
TEST_F(LoggerTest, LogRotation) {
    auto manager = create_manager();

    milo::LoggerConfig config{};
    config.console = false;
    config.max_bytes = 1024;
    config.backup_count = 2;

    milo::ErrorConfigMap configs = {
        {CameraError::Disconnected,
         {spdlog::level::err, "Rotation test", false}}
    };

    manager->set_logger("camera", configs, config);

    for (int i = 0; i < 100; ++i) {
        manager->report(
            "camera",
            CameraError::Disconnected,
            std::string(100, 'X')
        );
    }

    manager->get_logger_entry("camera").logger->flush();

    EXPECT_TRUE(fs::exists(log_dir / "camera.log"));
    EXPECT_TRUE(fs::exists(log_dir / "camera.1.log"));
    EXPECT_TRUE(fs::exists(log_dir / "camera.2.log"));
    EXPECT_LE(fs::file_size(log_dir / "camera.log"), 1024);
}

// Test 7: Log level filtering
TEST_F(LoggerTest, LogLevelFiltering) {
    auto manager = create_manager();

    milo::LoggerConfig config{};
    config.console = false;
    config.level = spdlog::level::warn;

    milo::ErrorConfigMap configs = {
        {CameraError::Disconnected,
         {spdlog::level::info, "INFO_MESSAGE", false}},
        {CameraError::Timeout,
         {spdlog::level::err, "ERROR_MESSAGE", false}}
    };

    manager->set_logger("camera", configs, config);

    manager->report("camera", CameraError::Disconnected);
    manager->report("camera", CameraError::Timeout);

    manager->get_logger_entry("camera").logger->flush();

    const auto contents = read_log("camera");

    EXPECT_EQ(contents.find("INFO_MESSAGE"), std::string::npos);
    EXPECT_NE(contents.find("ERROR_MESSAGE"), std::string::npos);
}

// Test 8: Concurrent logging
TEST_F(LoggerTest, ConcurrentLogging) {
    auto manager = create_manager();

    milo::LoggerConfig config{};
    config.console = false;
    config.max_bytes = 5 * 1024 * 1024;

    milo::ErrorConfigMap configs = {
        {CameraError::Disconnected,
         {spdlog::level::err, "CONCURRENT_MARKER", false}}
    };

    manager->set_logger("camera", configs, config);

    constexpr int thread_count = 4;
    constexpr int messages_per_thread = 100;

    std::vector<std::thread> threads;

    for (int i = 0; i < thread_count; ++i) {
        threads.emplace_back([&manager, i]() {
            for (int j = 0; j < messages_per_thread; ++j) {
                manager->report(
                    "camera",
                    CameraError::Disconnected,
                    "thread=" + std::to_string(i) +
                    " message=" + std::to_string(j)
                );
            }
        });
    }

    for (auto& thread : threads) {
        thread.join();
    }

    manager->get_logger_entry("camera").logger->flush();

    const auto contents = read_log("camera");

    std::size_t count = 0;
    std::size_t pos = 0;
    const std::string marker = "CONCURRENT_MARKER";

    while ((pos = contents.find(marker, pos)) != std::string::npos) {
        ++count;
        pos += marker.size();
    }

    EXPECT_EQ(count, 400u);
}

// Test 9: Notify user through Message Bus
TEST_F(LoggerTest, NotifyUserPublishesEvent) {
    auto manager = create_manager();

    std::atomic<bool> received{false};

    auto subscription = bus.subscribe(
        milo::ErrorTopic,
        [&received](const milo::ErrorEvent& event) {
            if (event.source == "camera" &&
                event.message.find("Camera disconnected") !=
                    std::string::npos) {
                received.store(true);
            }
        }
    );

    milo::ErrorConfigMap configs = {
        {CameraError::Disconnected,
         {spdlog::level::err, "Camera disconnected", true}}
    };

    manager->set_logger("camera", configs);
    manager->report("camera", CameraError::Disconnected);

    // Wait for asynchronous delivery (max 2 seconds)
    const auto deadline = std::chrono::steady_clock::now()
                        + std::chrono::seconds(2);

    while (!received.load() &&
           std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(
            std::chrono::milliseconds(5)
        );
    }

    EXPECT_TRUE(received.load());

    subscription.close();
}

// Test 10: Disabled notification does not publish
TEST_F(LoggerTest, NotifyUserFalseDoesNotPublish) {
    auto manager = create_manager();

    std::atomic<int> notification_count{0};

    auto subscription = bus.subscribe(
        milo::ErrorTopic,
        [&notification_count](const milo::ErrorEvent&) {
            notification_count.fetch_add(1);
        }
    );

    milo::ErrorConfigMap configs = {
        {CameraError::Disconnected,
         {spdlog::level::err, "Camera disconnected", false}}
    };

    manager->set_logger("camera", configs);
    manager->report("camera", CameraError::Disconnected);

    // Give the asynchronous worker time to process.
    std::this_thread::sleep_for(
        std::chrono::milliseconds(100)
    );

    EXPECT_EQ(notification_count.load(), 0);

    subscription.close();
}
