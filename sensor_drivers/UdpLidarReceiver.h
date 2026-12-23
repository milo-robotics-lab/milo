#pragma once

#include "ComponentInterface.h"
#include "LoopbackSocket.h"

namespace milo {

class UdpLidarReceiver final : public ComponentInterface {
public:
    explicit UdpLidarReceiver(std::uint16_t port = 49005) : port_(port) {}
    void start(Bus& bus) override;
    void stop() noexcept override { socket_.reset(); }
    std::uint16_t port() const { return socket_ ? socket_->port() : port_; }

private:
    std::uint16_t port_;
    std::unique_ptr<LoopbackSocket> socket_;
};

} // namespace milo
