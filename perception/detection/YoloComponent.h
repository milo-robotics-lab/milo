#pragma once
#include "core_systems/ComponentInterface.h"
#include "core_systems/Subscription.h"
#include "common/logging/LoggerManager.h"

#include "perception/detection/IYoloModel.h"
#include "core_systems/Bus.h"

#include <atomic>

namespace milo {

class YoloComponent final : public ComponentInterface {
public:
    YoloComponent(LoggerManager& logger, std::unique_ptr<IYoloModel> model);
    ~YoloComponent() override;
    void start(Bus& bus) override;
    void stop() noexcept override;
private:

    void process_frame(const CameraFrame& frame);
    std::string to_json(const DetectionResult& result) const;
    Subscription subscription_;
    std::atomic<bool> running{false};

    LoggerManager& logger_;

    std::unique_ptr<IYoloModel> model_;
    Bus* bus_ = nullptr;
};

}