#include "LoggerManager.h"

#include <spdlog/sinks/rotating_file_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>

#include <stdexcept>
#include <vector>
#include <iostream>

namespace milo {

LoggerManager::LoggerManager(
    std::filesystem::path log_dir,
    ErrorNotifier& notifier
) : log_dir_(std::move(log_dir)), notifier_(notifier)
{
    if (log_dir_.empty())
    {
        throw std::invalid_argument("Log directory cannot be empty");
    }
    std::filesystem::create_directories(log_dir_);
}

void LoggerManager::set_logger(
    const std::string &name, 
    const ErrorConfigMap& error_configs,
    const LoggerConfig& logger_config)
{
    std::lock_guard<std::mutex> lock(mutex_);

    if (name.empty()) 
    {
        throw std::invalid_argument("invalid logger name.");
    }
    if (loggers_.find(name) != loggers_.end())
    {
        throw std::invalid_argument("already registered.");
    }

    const std::string filename = log_dir_ / (name + ".log");

    std::vector<spdlog::sink_ptr> sinks;
    auto file_sink = std::make_shared<spdlog::sinks::rotating_file_sink_mt>(
        filename,
        logger_config.max_bytes,
        logger_config.backup_count
    );

    sinks.push_back(file_sink);

    if (logger_config.console)
    {
        auto mt = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
        sinks.push_back(mt);
    }

    auto logger = std::make_shared<spdlog::logger>(name, sinks.begin(), sinks.end());

    logger->set_level(logger_config.level);
    logger->set_pattern(logger_config.pattern);
    logger->flush_on(spdlog::level::err);

    loggers_.emplace(name, LoggerEntry{logger, std::move(error_configs)});
}

LoggerEntry LoggerManager::get_logger_entry(const std::string &name) const
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto logger = loggers_.find(name);
    if (logger == loggers_.end())
    {
        throw std::invalid_argument("Logger not found");
    }
    return logger->second;
}

void LoggerManager::report(const std::string &name, const ErrorCode& code, const std::string &additional_message)
{
    auto entry = get_logger_entry(name);

    auto error = entry.error_configs.find(code);
    if (error == entry.error_configs.end()) 
    {
        throw std::invalid_argument("Unknown error code");
    }
    const auto& error_code = error->first;
    const auto& error_config = error->second;
    const auto& logger = entry.logger;

    std::string message = error_config.message;
    if (!additional_message.empty()) {
        message += " " + additional_message;
    }
    // Write log
    logger->log(error_config.level, "{}: {}", error_code, message);

    if (error_config.notify_user)
    {
        notifier_.notify({name, message});
    }
}

}