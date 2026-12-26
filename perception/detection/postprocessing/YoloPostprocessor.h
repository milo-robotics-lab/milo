#pragma once

#include "perception/detection/types/Detection.h"
#include "perception/detection/types/LetterboxInfo.h"
#include "perception/detection/IYoloModel.h"

#include <cstddef>
#include <vector>

namespace milo {

class YoloPostprocessor : public IYoloModel {
public:
    explicit YoloPostprocessor(float confidence_threshold = 0.25f);
    ~YoloPostprocessor();

    std::vector<Detection> process(
        const float* output,
        size_t detection_count,
        const LetterboxInfo& info
    ) const;
private:
    float confidence_threshold_;
};

}