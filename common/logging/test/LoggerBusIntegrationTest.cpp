
#include <gtest/gtest.h>

#include "core_systems/ComponentManager.h"
#include "core_systems/Bus.h"
#include "core_systems/Subscription.h"
#include "common/errors/ErrorEvent.h"
#include "common/logging/LoggerComponent.h"
#include "mobile/MobileBridge.h"

#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <utility>

enum class CameraError {
    Disconnected
};

class ErrorReceiver : public milo::ComponentInterface {
public:
    void start(milo::Bus& bus) override {
        subscription_ = bus.subscribe(
            milo::ErrorTopic,
            [this](const milo::ErrorEvent& event) {
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    source_ = event.source;
                    message_ = event.message;
                    received_ = true;
                }
                cv_.notify_one();
            }
        );
    }

    void stop() noexcept override {
        subscription_.close();
    }

    bool wait_for_event() {
        std::unique_lock<std::mutex> lock(mutex_);

        return cv_.wait_for(
            lock,
            std::chrono::seconds(3),
            [this] { return received_; }
        );
    }

    std::string source() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return source_;
    }

    std::string message() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return message_;
    }

private:
    milo::Subscription subscription_;
    mutable std::mutex mutex_;
    std::condition_variable cv_;

    bool received_ = false;
    std::string source_;
    std::string message_;
};

TEST(LoggerBusIntegrationTest, ErrorIsPublished) {
    milo::ComponentManager manager;

    // Register MobileBridge
    manager.add(
        std::make_unique<milo::MobileBridge>()
    );

    // Register a test subscriber
    auto receiver = std::make_unique<ErrorReceiver>();
    auto* receiver_ptr = receiver.get();
    manager.add(std::move(receiver));

    // Register LoggerComponent
    auto logger_component =
        std::make_unique<milo::LoggerComponent>();

    auto* logger_ptr = logger_component.get();
    manager.add(std::move(logger_component));

    // Start all components
    ASSERT_NO_THROW(manager.start());

    milo::ErrorConfigMap configs = {
        {
            CameraError::Disconnected,
            {
                spdlog::level::err,
                "Camera disconnected",
                true
            }
        }
    };

    auto& logger = logger_ptr->get_logger();

    logger.set_logger("camera", configs);
    logger.report(
        "camera",
        CameraError::Disconnected
    );

    // Wait for notification
    const bool received = receiver_ptr->wait_for_event();

    if (received) {
        EXPECT_EQ(receiver_ptr->source(), "camera");
        EXPECT_EQ(
            receiver_ptr->message(),
            "Camera disconnected"
        );
    }

    manager.stop();

    EXPECT_TRUE(received);
}
