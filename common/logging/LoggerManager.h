#pragma once

#include <spdlog/spdlog.h>

#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

#include "common/errors/ErrorConfig.h"
#include "common/errors/ErrorNotifier.h"

namespace milo {

struct LoggerConfig {
    spdlog::level::level_enum level = spdlog::level::info;
    bool console = true;
    std::size_t max_bytes = 5 * 1024 * 1024;
    std::size_t backup_count = 3;
    std::string pattern = "[%Y-%m-%d %H:%M:%S.%e] [%n] [%l] %v";
};

struct LoggerEntry {
    std::shared_ptr<spdlog::logger> logger;
    ErrorConfigMap error_configs;
};

class LoggerManager {
public:
    explicit LoggerManager(std::filesystem::path log_dir, ErrorNotifier& notifier);
    void set_logger(const std::string& name, const ErrorConfigMap& error_config, const LoggerConfig& logger_config=LoggerConfig{});
    LoggerEntry get_logger_entry(
        const std::string& name
    ) const;
    void report(const std::string& name, const ErrorCode& code, const std::string& additional_message="");
protected:
private:
    mutable std::mutex mutex_;
    std::filesystem::path log_dir_;
    ErrorNotifier& notifier_;
    std::unordered_map<std::string, LoggerEntry> loggers_;
};

}