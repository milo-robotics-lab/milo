#include "CameraAssembler.h"
#include <cstring>
#include <utility>

namespace milo {

std::optional<CameraFrame> CameraAssembler::accept(const std::uint8_t* packet, std::size_t size) {
    if (size != packetSize || std::memcmp(packet, "ML01", 4) != 0) return {};
    std::uint64_t sequence = 0;
    for (int i = 4; i < 12; ++i) sequence = (sequence << 8) | packet[i];
    const unsigned index = (packet[12] << 8) | packet[13];
    if (!sequence || sequence < latest_ || index >= chunks) return {};
    if (sequence > latest_) {
        firstPacket_ = std::chrono::steady_clock::now();
        pixels_ = std::make_shared<std::vector<std::uint8_t>>(payload * chunks);
        received_.reset();
        latest_ = sequence;
    }
    if (received_[index]) return {};
    std::memcpy(pixels_->data() + index * payload, packet + 14, payload);
    received_.set(index);
    if (!received_.all()) return {};
    return CameraFrame{sequence, firstPacket_, "milo/front", width, height, width * 3, std::move(pixels_)};
}

} // namespace milo
