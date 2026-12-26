#pragma once

#include "core_systems/CameraFrame.h"
#include "perception/detection/types/Detection.h"
#include "perception/detection/types/LetterboxInfo.h"
#include "perception/detection/preprocessing/YoloPreprocessor.h"
#include "perception/detection/postprocessing/YoloPostprocessor.h"

#include <vector>

namespace milo {

class IYoloModel {
public:
    explicit IYoloModel(float confidence_threshold = 0.25f)
        : postprocessor_(confidence_threshold) {}
    virtual ~IYoloModel() = default;

    virtual void load() = 0;

    virtual std::vector<Detection> infer(
        const CameraFrame& frame
    ) = 0;

protected:
    // Called after model input dimensions are known
    void initialize_preprocessor(int width, int height) {
        preprocessor_ =
            std::make_unique<YoloPreprocessor>(width, height);
    }

    // Shared preprocessing
    LetterboxInfo preprocess(const CameraFrame& frame) {
        if (!preprocessor_) {
            throw std::logic_error(
                "YOLO preprocessor not initialized"
            );
        }

        return preprocessor_->process(frame);
    }

    // Shared postprocessing
    std::vector<Detection> postprocess(
        const float* output,
        std::size_t detection_count,
        const LetterboxInfo& info
    ) const {
        return postprocessor_.process(
            output,
            detection_count,
            info
        );
    }

    YoloPreprocessor& preprocessor() {
        if (!preprocessor_) {
            throw std::logic_error(
                "YOLO preprocessor not initialized"
            );
        }

        return *preprocessor_;
    }

private:
    std::unique_ptr<YoloPreprocessor> preprocessor_;
    YoloPostprocessor postprocessor_;
};

} // namespace milo