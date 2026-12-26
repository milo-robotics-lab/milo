#pragma once

#include "core_systems/CameraFrame.h"
#include "perception/detection/types/LetterboxInfo.h"

#include <opencv2/core.hpp>
#include <vector>

namespace milo {

class YoloPreprocessor {
public:
    YoloPreprocessor(int width, int height);
    ~YoloPreprocessor();

    LetterboxInfo process(const CameraFrame& frame);

    const std::vector<float>& buffer() const noexcept {
        return input_buffer_;
    }

    float* data() noexcept {
        return input_buffer_.data();
    }

    int width() const noexcept { return width_; }
    int height() const noexcept { return height_; }
private:
    int width_;
    int height_;

    // Reusable ONNX input buffer
    std::vector<float> input_buffer_;

    // Reusable resized RGB image
    cv::Mat resized_;
};

}