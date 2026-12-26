#pragma once

#include "perception/detection/IYoloModel.h"
#include "common/logging/LoggerManager.h"

#include <NvInfer.h>
#include <cuda_runtime_api.h>

#include <memory>
#include <string>
#include <vector>

namespace milo {

class TensorRTYoloModel final : public IYoloModel {
public:
    explicit TensorRTYoloModel(std::string model_path, LoggerManager& logger, float confidence_threshold = 0.25f);
    ~TensorRTYoloModel() override;

    void load() override;

    std::vector<Detection> infer(
        const CameraFrame& frame
    ) override;
private:
    std::string model_path_;
    LoggerManager& logger_;
};

}