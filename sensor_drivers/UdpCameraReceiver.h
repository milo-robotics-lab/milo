#pragma once

#include "ComponentInterface.h"
#include <cstdint>
#include <memory>

namespace milo {

class UdpCameraReceiver final : public ComponentInterface {
public:
    explicit UdpCameraReceiver(std::uint16_t port = 49000);
    ~UdpCameraReceiver() override;
    void start(Bus& bus) override;
    void stop() noexcept override;
    std::uint16_t port() const;

private:
    std::unique_ptr<class LoopbackSocket> listener_;
    std::uint16_t port_;
};

} // namespace milo
