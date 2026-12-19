#include "mobile/MobileBridge.h"
#include "core_systems/Bus.h"
#include "core_systems/ComponentManager.h"
#include "common/logging/LoggerComponent.h"

#include <chrono>
#include <thread>

enum class CameraError {
    Disconnected,
    Timeout
};

int main() {
    milo::ComponentManager manager;

    manager.add(std::make_unique<milo::MobileBridge>());

    auto component = std::make_unique<milo::LoggerComponent>();
    if (!component) { return 0; }
    auto* logger = component.get();

    manager.add(std::move(component));
    manager.start();

    milo::ErrorConfigMap configs = {
        {
            CameraError::Disconnected,
            {spdlog::level::err, "Camera disconnected", true}
        }
    };
    logger -> set_logger("camera", configs);
    logger -> report("camera", CameraError::Disconnected);

    manager.stop();

    return 0;
};