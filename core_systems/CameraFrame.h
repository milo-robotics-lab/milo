#pragma once

#include "Topic.h"
#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace milo {

// Pixels are interleaved RGB8. Storage stays valid while any consumer retains it.
struct CameraFrame {
    std::uint64_t sequence;
    std::chrono::steady_clock::time_point captured_at;
    std::string frame_id;
    unsigned width;
    unsigned height;
    unsigned row_stride_bytes;
    std::shared_ptr<const std::vector<std::uint8_t>> rgb8;
};

inline constexpr Topic<CameraFrame> camera_frames{"camera/frame"};

} // namespace milo
