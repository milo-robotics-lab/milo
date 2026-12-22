#include "UdpCameraReceiver.h"
#include "CameraAssembler.h"
#include "Bus.h"
#include "LoopbackSocket.h"

namespace milo {

UdpCameraReceiver::UdpCameraReceiver(std::uint16_t port) : port_(port) {}
UdpCameraReceiver::~UdpCameraReceiver() = default;
void UdpCameraReceiver::start(Bus& bus) {
    if (listener_) throw std::logic_error("Camera already running");
    listener_ = std::make_unique<LoopbackSocket>(port_,
        [&bus, assembler = CameraAssembler{}](std::string_view packet) mutable {
            auto data = reinterpret_cast<const std::uint8_t*>(packet.data());
            if (auto frame = assembler.accept(data, packet.size()))
                bus.publish(camera_frames, std::move(*frame));
        });
}
void UdpCameraReceiver::stop() noexcept { listener_.reset(); }
std::uint16_t UdpCameraReceiver::port() const {
    return listener_ ? listener_->port() : port_;
}

} // namespace milo
