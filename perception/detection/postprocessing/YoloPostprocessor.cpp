#include "YoloPostprocessor.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace milo {

YoloPostprocessor::YoloPostprocessor(
    float confidence_threshold
) : confidence_threshold_(confidence_threshold)
{
    if (!std::isfinite(confidence_threshold) ||
        confidence_threshold < 0.0f || 
        confidence_threshold > 1.0f)
    {
        throw std::invalid_argument("Invalid confidence threshold");
    }
}

std::vector<Detection> YoloPostprocessor::process(
    const float *output, size_t detection_count, const LetterboxInfo &info
) const
{
    if ((!output && detection_count != 0) ||
        info.scale_x <= 0 ||
        info.scale_y <= 0 ||
        info.original_width <= 0 ||
        info.original_height <= 0) 
    {
        throw std::invalid_argument("Invalid postprocessing input");
    }

    std::vector<Detection> detections;
    detections.reserve(std::min(detection_count, size_t{32}));

    for (size_t i = 0; i < detection_count; i++) 
    {
        // [x1, y1, x2, y2, confidence, class_id]
        const float* det = output + i * 6;

        bool valid = true;
        for (int j : {0, 1, 2, 3, 4, 5}) {
            if (!std::isfinite(det[j])) {
                valid = false;
                break;
            }
        }

        // confidence
        const float confidence = det[4];
        if (!valid || confidence < confidence_threshold_)
        {
            continue;
        }

        // class_id
        if (!valid || det[5] < 0.0f || det[5] > 2147483647.0f)
        {
            continue;
        }

        const float x1 = std::clamp(
            (det[0] - info.pad_x) / info.scale_x,
            0.0f,
            static_cast<float>(info.original_width)
        );
        const float x2 = std::clamp(
            (det[2] - info.pad_x) / info.scale_x,
            0.0f,
            static_cast<float>(info.original_width)
        );

        const float y1 = std::clamp(
            (det[1] - info.pad_y) / info.scale_y,
            0.0f,
            static_cast<float>(info.original_height)
        );
        const float y2 = std::clamp(
            (det[3] - info.pad_y) / info.scale_y,
            0.0f,
            static_cast<float>(info.original_height)
        );

        if (x2 <= x1 || y2 <= y1)
        {
            continue;
        }

        detections.push_back({
            static_cast<int>(det[5]),
            "",
            confidence,
            x1, y1, x2, y2
        });

    }
    return detections;
}

}