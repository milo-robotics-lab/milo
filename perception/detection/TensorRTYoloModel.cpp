#include "TensorRTYoloModel.h"

namespace milo {

TensorRTYoloModel::TensorRTYoloModel(
    std::string model_path, 
    LoggerManager& logger, 
    float confidence_threshold
) : IYoloModel(confidence_threshold),
    model_path_(std::move(model_path)),
    logger_(logger)
{
}

void TensorRTYoloModel::load()
{
}

std::vector<Detection> TensorRTYoloModel::infer(const CameraFrame &frame)
{
    return std::vector<Detection>();
}

}