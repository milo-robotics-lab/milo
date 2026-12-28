#pragma once

#include "DriveCommand.h"
#include <SDL2/SDL.h>
#include <bitset>
#include <string>

namespace milo {
class Bus;

// Owned by the viewer. SDL events and heartbeats run on the UI thread.
class SdlDriveInput {
public:
    explicit SdlDriveInput(Bus& bus) : bus_(bus) {}
    void handle(const SDL_Event& event, DriveClock::time_point now);
    void update(bool focused, DriveClock::time_point now);
    void stop(DriveClock::time_point now);
    std::string direction() const;

private:
    struct Tap {
        SDL_Scancode key = SDL_SCANCODE_UNKNOWN;
        DriveClock::time_point until{};
    };
    void clear();
    Bus& bus_;
    std::bitset<SDL_NUM_SCANCODES> held_;
    Tap forwardTap_, turnTap_;
    DriveClock::time_point nextPublish_{};
    int forward_ = 0, turn_ = 0;
    std::uint64_t sequence_ = 0;
    bool focused_ = false;
    bool braking_ = false;
    bool brakePressed_ = false;
};

} // namespace milo
