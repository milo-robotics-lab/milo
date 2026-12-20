
#pragma once

#include "core_systems/ComponentInterface.h"
#include "common/logging/LoggerManager.h"
#include "common/errors/ErrorNotifier.h"

#include <memory>
#include <stdexcept>

namespace milo {

class LoggerComponent : public ComponentInterface {
public:
    void start(Bus& bus) override {
        notifier_ = std::make_unique<ErrorNotifier>(bus);

        logger_ = std::make_unique<LoggerManager>(
            "logs", *notifier_
        );
    }

    void stop() noexcept override {
        logger_.reset();
        notifier_.reset();
    }

    LoggerManager& get_logger() {
        if (!logger_) {
            throw std::logic_error("Logger not initialized");
        }
        return *logger_;
    }

    void set_logger(
        const std::string& name,
        const ErrorConfigMap& configs
    ) {
        get_logger().set_logger(name, configs);
    }

    void report(const std::string& name, const ErrorCode& code, const std::string& additional_message="") {
        get_logger().report(name, code, additional_message);
    }

private:
    std::unique_ptr<ErrorNotifier> notifier_;
    std::unique_ptr<LoggerManager> logger_;
};

}
