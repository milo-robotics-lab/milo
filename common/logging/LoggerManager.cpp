#include "LoggerManager.h"

#include <spdlog/sinks/stdout_color_sinks.h>

#include <stdexcept>
#include <vector>

namespace milo {

LoggerManager::LoggerManager(
    const LoggerConfig& config
) : config_(config)
{
    if (!spdlog::thread_pool()) {
        spdlog::init_thread_pool(8192, 1);
    }

    // Docker captures stdout.
    auto console_sink =
        std::make_shared<spdlog::sinks::stdout_color_sink_mt>();

    console_sink->set_pattern(config_.pattern);
    sinks_.push_back(console_sink);
}

void LoggerManager::set_logger(
    const std::string &name, 
    const LogConfigMap& log_configs
)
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

    auto logger = std::make_shared<spdlog::async_logger>(
        name,
        sinks_.begin(),
        sinks_.end(),
        spdlog::thread_pool(),
        spdlog::async_overflow_policy::overrun_oldest
    );

    logger->set_level(config_.level);
    logger->flush_on(spdlog::level::err);

    loggers_.emplace(name, LoggerEntry{logger, log_configs});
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

std::shared_ptr<spdlog::logger> LoggerManager::get_logger(const std::string &name) const
{
    return get_logger_entry(name).logger;
}

void LoggerManager::report(const std::string &name, const LogCode& code, const std::string &additional_message)
{
    auto entry = get_logger_entry(name);

    auto error = entry.log_configs.find(code);
    if (error == entry.log_configs.end()) 
    {
        throw std::invalid_argument("Unknown error code");
    }
    const auto& error_code = error->first;
    const auto& log_config = error->second;
    const auto& logger = entry.logger;

    std::string message = log_config.message;
    if (!additional_message.empty()) {
        message += " " + additional_message;
    }
    // Write log
    logger->log(log_config.level, "{}: {}", error_code, message);
}

}