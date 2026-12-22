#include "CameraDisplay.h"
#include "Bus.h"
#include <stdexcept>
#include <utility>
#include <string>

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
        subscription_ = bus.subscribe(camera_frames, [this](const CameraFrame& frame) {
            if (!frame.rgb8 || frame.width != 640 || frame.height != 480 ||
                frame.row_stride_bytes != 1920 || frame.rgb8->size() != 921600) return;
            std::lock_guard<std::mutex> lock(mutex_);
            pending_ = frame;
        });
    } catch (...) {
        stop();
        throw;
    }
}

void CameraDisplay::stop() noexcept {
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
    for (;;) {
        SDL_Event event;
        bool redraw = false;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) return 0;
            if (event.type == SDL_WINDOWEVENT) redraw = true;
        }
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
        if (now - last >= 1000) {
            const auto readings = frames ? std::to_string(frames * 1000 / (now - last)) + " fps" : "Waiting for frames";
            SDL_SetWindowTitle(window_, ("Milo | camera/frame | " + readings).c_str());
            frames = 0;
            last = now;
        }
        SDL_Delay(5);
    }
}

} // namespace milo
