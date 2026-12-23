#include "SimulatedMotorDriver.h"
#include "WheelCommand.h"
#include "Bus.h"
#include <sstream>

namespace milo {

void SimulatedMotorDriver::start(Bus& bus) {
    if (socket_) throw std::logic_error("Motor driver already running");
    session_ = sequence_ = 0;
    socket_ = std::make_unique<LoopbackSocket>(feedbackPort_,
        [this, &bus, odometry = WheelOdometryCalculator(geometry_)](std::string_view packet) mutable {
            std::istringstream in{std::string(packet)};
            std::string tag, extra;
            std::int64_t session, sequence;
            double seconds, left, right;
            if (!(in >> tag >> session >> sequence >> seconds >> left >> right) ||
                tag != "ME1" || session <= 0 || sequence <= 0 || in >> extra) return;
            if (auto pose = odometry.update(session, sequence, seconds, left, right)) {
                {
                    std::lock_guard<std::mutex> guard(feedbackMutex_);
                    session_ = pose->session;
                    sequence_ = pose->sequence;
                }
                bus.publish(wheel_odometry, *pose);
            }
        });
    try {
        commands_ = bus.subscribe(wheel_commands, [this](const WheelCommand& wheels) {
            const double left = wheels.left_rpm * 6, right = wheels.right_rpm * 6;
            if (DriveClock::now() >= wheels.expires || !std::isfinite(left) || !std::isfinite(right)) {
                socket_->send(targetPort_, "MW2 0 0 0 0 0");
                return;
            }
            std::ostringstream out;
            // Echo the latest encoder sample so Isaac can check round-trip age
            // on its own clock, independently of the SDL input sequence.
            {
                std::lock_guard<std::mutex> guard(feedbackMutex_);
                out << "MW2 " << session_ << ' ' << sequence_ << ' ';
            }
            out << wheels.input_id << ' ' << left << ' ' << right;
            socket_->send(targetPort_, out.str());
        });
    } catch (...) {
        stop();
        throw;
    }
}

void SimulatedMotorDriver::stop() noexcept {
    commands_.close();
    if (socket_) socket_->send(targetPort_, "MW2 0 0 0 0 0");
    socket_.reset();
}

} // namespace milo
