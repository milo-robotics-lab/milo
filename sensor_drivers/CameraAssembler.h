#pragma once

#include "CameraFrame.h"
#include <bitset>
#include <optional>

namespace milo {

// ML01 is fixed-size RGB8 on loopback. Keep only the newest frame in flight.
class CameraAssembler {
public:
    static constexpr unsigned width = 640, height = 480;
    static constexpr unsigned chunks = 16, payload = width * height * 3 / chunks;
    static constexpr unsigned packetSize = 14 + payload;

    std::optional<CameraFrame> accept(const std::uint8_t* packet, std::size_t size);

private:
    std::uint64_t latest_ = 0;
    std::bitset<chunks> received_;
    std::shared_ptr<std::vector<std::uint8_t>> pixels_;
    std::chrono::steady_clock::time_point firstPacket_;
};

} // namespace milo
