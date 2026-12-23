#pragma once

#include "ComponentInterface.h"
#include "LoopbackSocket.h"
#include "Subscription.h"
#include "WheelOdometryCalculator.h"
#include <mutex>

namespace milo {

class SimulatedMotorDriver final : public ComponentInterface {
public:
    explicit SimulatedMotorDriver(WheelGeometry geometry, std::uint16_t feedbackPort = 49002,
                                  std::uint16_t targetPort = 49001)
        : geometry_(geometry), feedbackPort_(feedbackPort), targetPort_(targetPort) {}
    ~SimulatedMotorDriver() override { stop(); }
    void start(Bus& bus) override;
    void stop() noexcept override;
    std::uint16_t port() const { return socket_ ? socket_->port() : feedbackPort_; }

private:
    WheelGeometry geometry_;
    std::uint16_t feedbackPort_, targetPort_;
    std::unique_ptr<LoopbackSocket> socket_;
    Subscription commands_;
    std::mutex feedbackMutex_;
    std::uint64_t session_ = 0, sequence_ = 0;
};

} // namespace milo
