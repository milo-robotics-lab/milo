#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "core_systems/Topic.h"

namespace milo {

struct Detection {
    int class_id;
    std::string class_name;
    float confidence;
    float x1, y1, x2, y2;
};

struct DetectionResult {
    std::uint64_t frame_sequence;
    std::string frame_id;
    std::vector<Detection> detections;
};

inline constexpr Topic<std::string> yolo_detections{
    "yolo/detections"
};

} // namespace milo