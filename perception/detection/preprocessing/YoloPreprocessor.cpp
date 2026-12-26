#include "YoloPreprocessor.h"

#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>

namespace milo {

YoloPreprocessor::YoloPreprocessor(
    int width, 
    int height
) : width_(width), height_(height)
{
    if (width_ == 0 || height == 0)
    {
        throw std::invalid_argument("Invalid YOLO input dimensions");
    }

    input_buffer_.resize(static_cast<size_t>(3) * width_ * height_);
}

LetterboxInfo YoloPreprocessor::process(const CameraFrame &frame)
{
    if (!frame.rgb8 || frame.width == 0 || frame.height == 0)
    {
        throw std::invalid_argument("Invalid camera frame");
    }

    const size_t src_w = frame.width;
    const size_t src_h = frame.height;
    const size_t stride = frame.row_stride_bytes;

    if (src_w > static_cast<size_t>(std::numeric_limits<int>::max()) ||
        src_h > static_cast<size_t>(std::numeric_limits<int>::max()) ||
        src_w > stride / 3 ||
        stride > frame.rgb8->size() / src_h
    )
    {
        throw std::invalid_argument("Invalid RGB8 layout");
    }

    const int sw = static_cast<int>(src_w);
    const int sh = static_cast<int>(src_h);

    // LetterBox
    const float scale = std::min(
        static_cast<float>(width_) / sw,
        static_cast<float>(height_) / sh
    );
    const int rw = std::clamp(
        static_cast<int>(std::round(sw * scale)),
        1, width_
    );
    const int rh = std::clamp(
        static_cast<int>(std::round(sh * scale)),
        1, height_
    );

    LetterboxInfo info;

    info.original_width = sw;
    info.original_height = sh;

    info.scale_x = static_cast<float>(rw) / sw;
    info.scale_y = static_cast<float>(rh) / sh;

    info.pad_x = (width_ - rw) / 2;
    info.pad_y = (height_ - rh) / 2;

    // Wrap existing RGB8 buffer (no copy)
    cv::Mat source(
        sh,
        sw,
        CV_8UC3,
        const_cast<std::uint8_t*>(frame.rgb8->data()),
        stride
    );
    cv::resize(
        source,
        resized_,
        cv::Size(rw, rh),
        0,
        0,
        cv::INTER_LINEAR
    );

    constexpr float norm = 1.0f / 255.0f;

    std::fill(
        input_buffer_.begin(),
        input_buffer_.end(),
        114.0f * norm
    );

    const size_t plane = static_cast<size_t>(width_) * height_;

    for (int y = 0; y < rh; y++)
    {
        const auto* row = resized_.ptr<std::uint8_t>(y);
        const size_t dst_row = static_cast<size_t>(y + info.pad_y) * width_;
        for (int x = 0; x < rw; x++) {
            const size_t src_index = static_cast<size_t>(x) * 3;
            const size_t dst_index = dst_row + x + info.pad_x;

            input_buffer_[dst_index] = row[src_index] * norm; // R
            input_buffer_[plane + dst_index] = row[src_index + 1] * norm; // G
            input_buffer_[plane * 2 + dst_index] = row[src_index + 2] * norm; // B
        }
    }

    return info;
}

}