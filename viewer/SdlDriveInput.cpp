#include "SdlDriveInput.h"
#include "Bus.h"

namespace milo {
using namespace std::chrono_literals;
namespace {
constexpr double driveSpeedMps = 0.35;
constexpr double steeringRadS = 0.4;  // 0.875 m turn radius at drive speed.
constexpr double pivotRadS = 1.6;
}

void SdlDriveInput::clear() {
    held_.reset();
    forwardTap_ = turnTap_ = {};
}

void SdlDriveInput::stop(DriveClock::time_point now) {
    clear();
    focused_ = braking_ = false;
    forward_ = turn_ = 0;
    bus_.publish(manual_drive, {DriveSource::Manual, now, 0, 0, ++sequence_});
    nextPublish_ = now + 20ms;
}

void SdlDriveInput::handle(const SDL_Event& event, DriveClock::time_point now) {
    if (event.type == SDL_WINDOWEVENT) {
        if (event.window.event == SDL_WINDOWEVENT_FOCUS_LOST ||
            event.window.event == SDL_WINDOWEVENT_MINIMIZED) stop(now);
        if (event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) focused_ = true;
        return;
    }
    if (!focused_ || (event.type != SDL_KEYDOWN && event.type != SDL_KEYUP)) return;
    const auto key = event.key.keysym.scancode;
    const bool down = event.type == SDL_KEYDOWN;
    if (key == SDL_SCANCODE_SPACE) {
        brakePressed_ |= down;
        braking_ = down;
        clear();
        return;
    }
    if (down && (event.key.keysym.mod & (KMOD_CTRL | KMOD_ALT | KMOD_SHIFT | KMOD_GUI))) {
        clear();
        return;
    }
    if (braking_ || event.key.repeat) return;
    // A whole chord can arrive in one poll. A tap only replaces a previous
    // tap on its own axis, so steering never cancels forward motion.
    switch (key) {
        case SDL_SCANCODE_W: case SDL_SCANCODE_UP:
        case SDL_SCANCODE_S: case SDL_SCANCODE_DOWN:
            if (down) forwardTap_ = {key, now + 100ms};
            break;
        case SDL_SCANCODE_A: case SDL_SCANCODE_LEFT:
        case SDL_SCANCODE_D: case SDL_SCANCODE_RIGHT:
            if (down) turnTap_ = {key, now + 100ms};
            break;
        default: return;
    }
    held_.set(key, down);
}

void SdlDriveInput::update(bool focused, DriveClock::time_point now) {
    if (!focused && focused_) stop(now);
    focused_ = focused;
    auto active = [&](SDL_Scancode key) {
        return held_[key] || (forwardTap_.key == key && now < forwardTap_.until)
                          || (turnTap_.key == key && now < turnTap_.until);
    };
    const int forward = (active(SDL_SCANCODE_W) || active(SDL_SCANCODE_UP))
                      - (active(SDL_SCANCODE_S) || active(SDL_SCANCODE_DOWN));
    const int turn = (active(SDL_SCANCODE_A) || active(SDL_SCANCODE_LEFT))
                   - (active(SDL_SCANCODE_D) || active(SDL_SCANCODE_RIGHT));
    if (!brakePressed_ && forward == forward_ && turn == turn_ && now < nextPublish_) return;
    const bool idle = !held_.any() && !braking_ && !brakePressed_ &&
                      !forward && !turn && !forward_ && !turn_;
    brakePressed_ = false;
    forward_ = forward;
    turn_ = turn;
    const double yawRate = forward ? steeringRadS : pivotRadS;
    bus_.publish(manual_drive, {DriveSource::Manual, now, forward * driveSpeedMps,
                                turn * yawRate, ++sequence_, idle});
    nextPublish_ = now + 20ms;
}

std::string SdlDriveInput::direction() const {
    if (!focused_) return "Click to drive";
    if (braking_) return "Brake";
    if (!forward_ && !turn_) return "WASD / arrows";
    std::string keys;
    if (forward_) keys += forward_ > 0 ? 'W' : 'S';
    if (forward_ && turn_) keys += '+';
    if (turn_) keys += turn_ > 0 ? 'A' : 'D';
    return keys;
}

} // namespace milo
