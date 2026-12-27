#pragma once

#include "CameraFrame.h"
#include "ComponentInterface.h"
#include "Subscription.h"
#include "WheelOdometry.h"
#include "SdlDriveInput.h"
#include <mutex>
#include <optional>
#include <SDL2/SDL.h>

namespace milo {

class CameraDisplay final : public ComponentInterface {
public:
    ~CameraDisplay() override { stop(); }
    void start(Bus& bus) override;
    void stop() noexcept override;
    int run();

private:
    std::optional<SdlDriveInput> input_;
    SDL_Window* window_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    SDL_Texture* texture_ = nullptr;
    std::mutex mutex_;
    CameraFrame pending_{};
    std::optional<WheelOdometry> odometry_;
    Subscription subscription_, odometrySubscription_;
};

} // namespace milo
