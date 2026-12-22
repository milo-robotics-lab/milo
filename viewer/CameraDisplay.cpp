#include "CameraDisplay.h"
#include "Bus.h"
#include <stdexcept>
#include <utility>
#include <sstream>
#include <iomanip>
#include <iostream>

namespace milo {

void CameraDisplay::start(Bus& bus) {
    if (SDL_Init(SDL_INIT_VIDEO)) throw std::runtime_error(SDL_GetError());
    try {
        window_ = SDL_CreateWindow("Milo | Waiting for camera/frame", 760, 320, 640, 480,
                                   SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALWAYS_ON_TOP);
        if (!window_) throw std::runtime_error(SDL_GetError());
        renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_SOFTWARE);
        if (!renderer_) throw std::runtime_error(SDL_GetError());
        SDL_RenderSetLogicalSize(renderer_, 640, 480);
        texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STREAMING, 640, 480);
        if (!texture_) throw std::runtime_error(SDL_GetError());
        if (drive_) {
            input_.emplace(bus);
        }
        subscription_ = bus.subscribe(camera_frames, [this](const CameraFrame& frame) {
            if (!frame.rgb8 || frame.width != 640 || frame.height != 480 ||
                frame.row_stride_bytes != 1920 || frame.rgb8->size() != 921600) return;
            std::lock_guard<std::mutex> lock(mutex_);
            pending_ = frame;
        });
        odometrySubscription_ = bus.subscribe(wheel_odometry, [this](const WheelOdometry& pose) {
            std::lock_guard<std::mutex> lock(mutex_);
            odometry_ = pose;
        });
    } catch (...) {
        stop();
        throw;
    }
}

void CameraDisplay::stop() noexcept {
    input_.reset();
    odometrySubscription_.close();
    subscription_.close();
    if (texture_) SDL_DestroyTexture(std::exchange(texture_, nullptr));
    if (renderer_) SDL_DestroyRenderer(std::exchange(renderer_, nullptr));
    if (window_) SDL_DestroyWindow(std::exchange(window_, nullptr));
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

// Only the main thread calls SDL. The bus worker never waits for rendering.
int CameraDisplay::run() {
    unsigned frames = 0;
    auto last = SDL_GetTicks();
    bool haveImage = false;
    std::string direction, readings = "Waiting for frames", poseText;
    for (;;) {
        SDL_Event event;
        bool redraw = false;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) {
                if (input_) input_->stop(DriveClock::now());
                return 0;
            }
            if (input_) input_->handle(event, DriveClock::now());
            if (event.type == SDL_WINDOWEVENT) redraw = true;
        }
        const bool focused = SDL_GetKeyboardFocus() == window_;
        if (input_) input_->update(focused, DriveClock::now());
        CameraFrame frame;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            frame = std::move(pending_);
        }
        if (frame.rgb8) {
            if (SDL_UpdateTexture(texture_, nullptr, frame.rgb8->data(), frame.row_stride_bytes))
                throw std::runtime_error(SDL_GetError());
            ++frames;
            redraw = haveImage = true;
        }
        if (redraw) {
            SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
            SDL_RenderClear(renderer_);
            if (haveImage) SDL_RenderCopy(renderer_, texture_, nullptr, nullptr);
            SDL_RenderPresent(renderer_);
        }
        const auto now = SDL_GetTicks();
        const auto current = input_ ? input_->direction() : "camera/frame";
        const bool refresh = now - last >= 1000;
        if (refresh) {
            poseText.clear();
            readings = frames ? std::to_string(frames * 1000 / (now - last)) + " fps" : "Waiting for frames";
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if (odometry_) {
                    std::ostringstream pose;
                    pose << std::fixed << std::setprecision(3)
                         << odometry_->x_m << ", " << odometry_->y_m << " m  "
                         << odometry_->yaw_rad << " rad";
                    std::cout << "Milo | " << current << " | " << readings << " | wheel/odometry " << pose.str()
                              << " | sim " << odometry_->simulation_s << " s" << std::endl;
                    poseText = " | " + pose.str();
                    odometry_.reset();
                }
            }
            frames = 0;
            last = now;
        }
        if (refresh || current != direction) {
            direction = current;
            const auto title = "Milo | " + direction + " | " + readings + poseText;
            SDL_SetWindowTitle(window_, title.c_str());
        }
        SDL_Delay(5);
    }
}

} // namespace milo
