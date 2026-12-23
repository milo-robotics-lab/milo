#include "DriveManager.h"
#include "Bus.h"

namespace milo {

void DriveManager::start(Bus& bus) {
    if (running_) throw std::logic_error("DriveManager already running");
    arbiter_ = DriveCommandArbiter(allowAutonomy_);
    auto receive = [this](DriveSource expected, const DriveCommand& command) {
        if (expected != command.source) return;
        std::lock_guard<std::mutex> guard(mutex_);
        arbiter_.accept(command, DriveClock::now());
    };
    try {
        manual_ = bus.subscribe(manual_drive, [receive](const DriveCommand& c) {
            receive(DriveSource::Manual, c);
        });
        autonomous_ = bus.subscribe(autonomous_drive, [receive](const DriveCommand& c) {
            receive(DriveSource::Autonomous, c);
        });
        running_ = true;
        // One publisher orders decisions and brakes even when all inputs go silent.
        timer_ = std::thread([this, &bus] {
            while (running_) {
                {
                    std::lock_guard<std::mutex> guard(mutex_);
                    auto selected = arbiter_.select(DriveClock::now());
                    bus.publish(wheel_commands, calculator_.calculate(
                        selected, selected.issued + DriveCommandArbiter::timeout));
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
            }
        });
    } catch (...) {
        stop();
        throw;
    }
}

void DriveManager::stop() noexcept {
    running_ = false;
    if (timer_.joinable()) timer_.join();
    manual_.close();
    autonomous_.close();
}

} // namespace milo
