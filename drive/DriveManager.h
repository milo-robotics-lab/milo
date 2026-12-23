#pragma once

#include "ComponentInterface.h"
#include "DriveCommandArbiter.h"
#include "Subscription.h"
#include "WheelSpeedCalculator.h"
#include <atomic>
#include <mutex>
#include <thread>

namespace milo {

class DriveManager final : public ComponentInterface {
public:
    explicit DriveManager(WheelGeometry geometry, bool allowAutonomy = false)
        : calculator_(geometry), allowAutonomy_(allowAutonomy) {}
    ~DriveManager() override { stop(); }
    void start(Bus& bus) override;
    void stop() noexcept override;

private:
    WheelSpeedCalculator calculator_;
    bool allowAutonomy_;
    std::mutex mutex_;
    DriveCommandArbiter arbiter_;
    Subscription manual_, autonomous_;
    std::atomic<bool> running_{false};
    std::thread timer_;
};

} // namespace milo
