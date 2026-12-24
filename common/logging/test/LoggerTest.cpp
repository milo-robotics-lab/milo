#include <gtest/gtest.h>

#include "common/logging/LoggerManager.h"

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
namespace {

// Each severity has a separate strongly typed enum, as requested.
enum class TraceLog    { Heartbeat };
enum class DebugLog    { FrameReceived, TrackingUpdated };
enum class InfoLog     { CameraStarted, ModelLoaded };
enum class WarningLog  { LowFPS, Reconnecting };
enum class ErrorLog    { ConnectionFailed, InferenceFailed };
enum class CriticalLog { SystemFailure };

// ONE map containing codes from ALL six enum types.
milo::LogConfigMap make_log_configs() {
    return {
        {TraceLog::Heartbeat,          {spdlog::level::trace,    "Heartbeat"}},
        {DebugLog::FrameReceived,      {spdlog::level::debug,    "Frame received"}},
        {DebugLog::TrackingUpdated,    {spdlog::level::debug,    "Tracking updated"}},
        {InfoLog::CameraStarted,       {spdlog::level::info,     "Camera started"}},
        {InfoLog::ModelLoaded,         {spdlog::level::info,     "Model loaded"}},
        {WarningLog::LowFPS,           {spdlog::level::warn,     "Low FPS"}},
        {WarningLog::Reconnecting,     {spdlog::level::warn,     "Reconnecting"}},
        {ErrorLog::ConnectionFailed,   {spdlog::level::err,      "Connection failed"}},
        {ErrorLog::InferenceFailed,    {spdlog::level::err,      "Inference failed"}},
        {CriticalLog::SystemFailure,   {spdlog::level::critical, "System failure"}}
    };
}

std::string read_file(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::size_t count_substring(const std::string& text, const std::string& needle) {
    std::size_t count = 0;
    std::size_t pos = 0;
    while ((pos = text.find(needle, pos)) != std::string::npos) {
        ++count;
        pos += needle.size();
    }
    return count;
}

class LoggerTest : public ::testing::Test {
protected:
    fs::path dir_;
    milo::LoggerConfig config_;

    void SetUp() override {
        static std::atomic<unsigned long> next{0};
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        dir_ = fs::temp_directory_path() /
            ("milo-logger-test-" + std::to_string(stamp) + "-" +
             std::to_string(next.fetch_add(1)));
        fs::create_directories(dir_);
        config_.console = false;
        config_.level = spdlog::level::trace;
    }

    void TearDown() override {
        std::error_code ec;
        fs::remove_all(dir_, ec);
    }

    fs::path logfile() const { return dir_ / "milo.log"; }
};

TEST_F(LoggerTest, ConstructorCreatesDirectoryAndLogFile) {
    const auto target = dir_ / "nested" / "logs";
    milo::LoggerManager manager(target, config_);
    EXPECT_TRUE(fs::is_directory(target));
    EXPECT_TRUE(fs::exists(target / "milo.log"));
}

TEST_F(LoggerTest, RejectsEmptyLogDirectory) {
    EXPECT_THROW(milo::LoggerManager manager(fs::path{}, config_),
                 std::invalid_argument);
}

TEST_F(LoggerTest, RejectsZeroRotationSize) {
    config_.max_bytes = 0;
    EXPECT_THROW(milo::LoggerManager manager(dir_, config_),
                 std::invalid_argument);
}

TEST_F(LoggerTest, RejectsEmptyLoggerName) {
    milo::LoggerManager manager(dir_, config_);
    EXPECT_THROW(manager.set_logger(""), std::invalid_argument);
}

TEST_F(LoggerTest, RejectsDuplicateLoggerRegistration) {
    milo::LoggerManager manager(dir_, config_);
    manager.set_logger("Camera");
    EXPECT_THROW(manager.set_logger("Camera"), std::invalid_argument);
}

TEST_F(LoggerTest, RejectsUnknownLogger) {
    milo::LoggerManager manager(dir_, config_);
    EXPECT_THROW(manager.get_logger("missing"), std::invalid_argument);
    EXPECT_THROW(manager.get_logger_entry("missing"), std::invalid_argument);
}

TEST_F(LoggerTest, GetLoggerReturnsSameSharedInstance) {
    milo::LoggerManager manager(dir_, config_);
    manager.set_logger("Camera");
    EXPECT_EQ(manager.get_logger("Camera"), manager.get_logger("Camera"));
    EXPECT_EQ(manager.get_logger("Camera"), manager.get_logger_entry("Camera").logger);
}

TEST_F(LoggerTest, NormalSpdlogMethodsNeedNoLogCode) {
    milo::LoggerManager manager(dir_, config_);
    manager.set_logger("Camera"); // no LogConfigMap needed
    auto logger = manager.get_logger("Camera");
    logger->trace("TRACE_DIRECT");
    logger->debug("DEBUG_DIRECT");
    logger->info("INFO_DIRECT");
    logger->warn("WARN_DIRECT");
    logger->error("ERROR_DIRECT");
    logger->critical("CRITICAL_DIRECT");
    logger->flush();
    const auto content = read_file(logfile());
    for (const auto* message : {"TRACE_DIRECT", "DEBUG_DIRECT", "INFO_DIRECT",
                                "WARN_DIRECT", "ERROR_DIRECT", "CRITICAL_DIRECT"}) {
        EXPECT_NE(content.find(message), std::string::npos) << message;
    }
}

TEST_F(LoggerTest, AllSeparatedEnumTypesUseOneMap) {
    const auto configs = make_log_configs();
    ASSERT_EQ(configs.size(), 10u);
    milo::LoggerManager manager(dir_, config_);
    manager.set_logger("Camera", configs);
    manager.report("Camera", TraceLog::Heartbeat);
    manager.report("Camera", DebugLog::FrameReceived);
    manager.report("Camera", InfoLog::CameraStarted);
    manager.report("Camera", WarningLog::LowFPS);
    manager.report("Camera", ErrorLog::ConnectionFailed);
    manager.report("Camera", CriticalLog::SystemFailure);
    manager.get_logger("Camera")->flush();
    const auto text = read_file(logfile());
    for (const auto* message : {"Heartbeat", "Frame received", "Camera started",
                                "Low FPS", "Connection failed", "System failure"}) {
        EXPECT_NE(text.find(message), std::string::npos) << message;
    }
    for (const auto* level : {"[trace]", "[debug]", "[info]", "[warning]", "[error]", "[critical]"}) {
        EXPECT_NE(text.find(level), std::string::npos) << level;
    }
}

TEST_F(LoggerTest, AdditionalMessageIsAppended) {
    milo::LoggerManager manager(dir_, config_);
    manager.set_logger("YOLO", make_log_configs());
    manager.report("YOLO", ErrorLog::InferenceFailed, "frame=42");
    manager.get_logger("YOLO")->flush();
    EXPECT_NE(read_file(logfile()).find("Inference failed frame=42"), std::string::npos);
}

TEST_F(LoggerTest, UnknownLogCodeThrows) {
    milo::LoggerManager manager(dir_, config_);
    manager.set_logger("Camera", make_log_configs());
    enum class UnregisteredCode { Absent };
    EXPECT_THROW(manager.report("Camera", UnregisteredCode::Absent), std::invalid_argument);
}

TEST_F(LoggerTest, CodesFromDifferentEnumsDoNotCollide) {
    enum class OtherInfo { CameraStarted = 0 };
    milo::LogConfigMap configs = {
        {InfoLog::CameraStarted, {spdlog::level::info, "FIRST_TYPE"}},
        {OtherInfo::CameraStarted, {spdlog::level::info, "SECOND_TYPE"}}
    };
    ASSERT_EQ(configs.size(), 2u);
    milo::LoggerManager manager(dir_, config_);
    manager.set_logger("Camera", configs);
    manager.report("Camera", InfoLog::CameraStarted);
    manager.report("Camera", OtherInfo::CameraStarted);
    manager.get_logger("Camera")->flush();
    const auto text = read_file(logfile());
    EXPECT_NE(text.find("FIRST_TYPE"), std::string::npos);
    EXPECT_NE(text.find("SECOND_TYPE"), std::string::npos);
}

TEST_F(LoggerTest, SeparateLoggersShareSingleFileAndIncludeNames) {
    milo::LoggerManager manager(dir_, config_);
    manager.set_logger("Camera");
    manager.set_logger("YOLO");
    manager.get_logger("Camera")->info("CAMERA_EVENT");
    manager.get_logger("YOLO")->warn("YOLO_EVENT");
    manager.get_logger("Camera")->flush();
    manager.get_logger("YOLO")->flush();
    const auto text = read_file(logfile());
    EXPECT_NE(text.find("[Camera] [info] CAMERA_EVENT"), std::string::npos);
    EXPECT_NE(text.find("[YOLO] [warning] YOLO_EVENT"), std::string::npos);
    EXPECT_FALSE(fs::exists(dir_ / "Camera.log"));
    EXPECT_FALSE(fs::exists(dir_ / "YOLO.log"));
}

TEST_F(LoggerTest, EventsAppearInWriteOrderWithSharedSink) {
    milo::LoggerManager manager(dir_, config_);
    manager.set_logger("Camera");
    manager.set_logger("YOLO");
    manager.get_logger("Camera")->info("FIRST_EVENT");
    manager.get_logger("YOLO")->info("SECOND_EVENT");
    manager.get_logger("Camera")->info("THIRD_EVENT");
    manager.get_logger("Camera")->flush();
    const auto text = read_file(logfile());
    const auto a = text.find("FIRST_EVENT");
    const auto b = text.find("SECOND_EVENT");
    const auto c = text.find("THIRD_EVENT");
    ASSERT_NE(a, std::string::npos);
    ASSERT_NE(b, std::string::npos);
    ASSERT_NE(c, std::string::npos);
    EXPECT_LT(a, b);
    EXPECT_LT(b, c);
}

TEST_F(LoggerTest, LoggerLevelFiltersLowerSeverity) {
    config_.level = spdlog::level::warn;
    milo::LoggerManager manager(dir_, config_);
    manager.set_logger("Camera", make_log_configs());
    auto logger = manager.get_logger("Camera");
    logger->debug("HIDDEN_DEBUG");
    logger->info("HIDDEN_INFO");
    manager.report("Camera", WarningLog::LowFPS);
    manager.report("Camera", ErrorLog::ConnectionFailed);
    logger->flush();
    const auto text = read_file(logfile());
    EXPECT_EQ(text.find("HIDDEN_DEBUG"), std::string::npos);
    EXPECT_EQ(text.find("HIDDEN_INFO"), std::string::npos);
    EXPECT_NE(text.find("Low FPS"), std::string::npos);
    EXPECT_NE(text.find("Connection failed"), std::string::npos);
}

TEST_F(LoggerTest, CustomPatternIsAppliedToSharedSink) {
    config_.pattern = "[%n][%l] %v";
    milo::LoggerManager manager(dir_, config_);
    manager.set_logger("SLAM");
    manager.get_logger("SLAM")->error("LOST_TRACK");
    manager.get_logger("SLAM")->flush();
    EXPECT_NE(read_file(logfile()).find("[SLAM][error] LOST_TRACK"), std::string::npos);
}

TEST_F(LoggerTest, WritesFromMultipleThreadsWithoutLosingMessages) {
    milo::LoggerManager manager(dir_, config_);
    manager.set_logger("Camera");
    manager.set_logger("YOLO");
    constexpr int workers = 4;
    constexpr int messages = 100;
    std::vector<std::thread> threads;
    for (int t = 0; t < workers; ++t) {
        threads.emplace_back([&, t] {
            auto logger = manager.get_logger(t % 2 == 0 ? "Camera" : "YOLO");
            for (int i = 0; i < messages; ++i) {
                logger->info("THREAD_MESSAGE t={} i={}", t, i);
            }
        });
    }
    for (auto& thread : threads) thread.join();
    manager.get_logger("Camera")->flush();
    EXPECT_EQ(count_substring(read_file(logfile()), "THREAD_MESSAGE"),
              static_cast<std::size_t>(workers * messages));
}

TEST_F(LoggerTest, ConcurrentGetLoggerIsSafe) {
    milo::LoggerManager manager(dir_, config_);
    manager.set_logger("Camera");
    auto expected = manager.get_logger("Camera");
    std::atomic<bool> mismatch{false};
    std::vector<std::thread> threads;
    for (int t = 0; t < 8; ++t) {
        threads.emplace_back([&] {
            for (int i = 0; i < 250; ++i) {
                if (manager.get_logger("Camera") != expected) mismatch = true;
            }
        });
    }
    for (auto& thread : threads) thread.join();
    EXPECT_FALSE(mismatch.load());
}

TEST_F(LoggerTest, RotationKeepsAtMostConfiguredBackups) {
    config_.max_bytes = 256;
    config_.backup_count = 2;
    milo::LoggerManager manager(dir_, config_);
    manager.set_logger("Camera");
    auto logger = manager.get_logger("Camera");
    for (int i = 0; i < 100; ++i) {
        logger->info("rotation event={} payload=abcdefghijklmnopqrstuvwx", i);
    }
    logger->flush();
    EXPECT_TRUE(fs::exists(logfile()));
    EXPECT_TRUE(fs::exists(dir_ / "milo.1.log"));
    EXPECT_FALSE(fs::exists(dir_ / "milo.3.log"));
}

} // namespace
