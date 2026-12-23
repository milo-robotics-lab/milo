#pragma once

#include <spdlog/spdlog.h>

#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>
#include <spdlog/sinks/sink.h>

#include "common/logging/LogConfig.h"

namespace milo {

struct LoggerConfig {
    spdlog::level::level_enum level = spdlog::level::debug;
    bool console = true;
    std::size_t max_bytes = 5 * 1024 * 1024;
    std::size_t backup_count = 3;
    std::string pattern = "[%Y-%m-%d %H:%M:%S.%e] [%n] [%l] %v";
};

struct LoggerEntry {
    std::shared_ptr<spdlog::logger> logger;
    LogConfigMap log_configs;
};

class LoggerManager {
public:
    explicit LoggerManager(std::filesystem::path log_dir, const LoggerConfig& config = {});
    void set_logger(const std::string& name, const LogConfigMap& log_configs={});
    LoggerEntry get_logger_entry(
        const std::string& name
    ) const;
    std::shared_ptr<spdlog::logger> get_logger(
        const std::string& name
    ) const;
    void report(const std::string& name, const LogCode& code, const std::string& additional_message="");
protected:
private:
    mutable std::mutex mutex_;
    std::filesystem::path log_dir_;
    std::unordered_map<std::string, LoggerEntry> loggers_;

    LoggerConfig config_;
    std::vector<spdlog::sink_ptr> sinks_;
};

}