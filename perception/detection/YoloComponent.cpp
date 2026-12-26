#include "YoloComponent.h"
#include "Bus.h"
#include "CameraFrame.h"
#include "YoloLog.h"

#include <iostream>
#include <nlohmann/json.hpp>

namespace milo {

YoloComponent::YoloComponent(
    LoggerManager& logger, 
    std::unique_ptr<IYoloModel> model
) : logger_(logger), model_(std::move(model))
{
    if(!model_)
    {
        logger.report("yolo", YoloError::ModelLoadFailed);
        throw std::invalid_argument("YOLO model is null");
    }
}

YoloComponent::~YoloComponent()
{
}

void YoloComponent::start(Bus &bus)
{
    try {
        logger_.report("yolo", YoloDebug::ModelLoading);
        model_ -> load();
        logger_.report("yolo", YoloInfo::ModelLoaded);
    } catch(...) {
        logger_.report("yolo", YoloError::ModelLoadFailed);
        throw;
    }

    try {
        logger_.report("yolo", YoloDebug::SubscriptionStarting);
        subscription_ = bus.subscribe(
            camera_frames,
            [this](const CameraFrame& frame) {
                process_frame(frame);
            }
        );

        bus_ = &bus;
        logger_.report("yolo", YoloInfo::SubscriptionStarted);
    } catch(...) {
        logger_.report("yolo", YoloError::SubscriptionFailed);
        throw;
    }
}

void YoloComponent::stop() noexcept
{
    try {
        subscription_.close();
        bus_ = nullptr;
        logger_.report("yolo", YoloInfo::SubscriptionStopped);
    } catch (const std::exception& e) {
        logger_.report("yolo", YoloError::SubscriptionStopFailed, e.what());
    }
}

void YoloComponent::process_frame(const CameraFrame& frame)
{
    try {
        logger_.report(
            "yolo", 
            YoloTrace::FrameReceived, 
            "[" + std::to_string(frame.sequence) + "]" + "width: " + std::to_string(frame.width) + "height: " + std::to_string(frame.height)
        );
        if (!frame.rgb8 || frame.rgb8->empty()) {
            logger_.report("yolo", YoloWarning::EmptyFrame);
            return;
        }

        std::vector<Detection> detections = model_ -> infer(frame);
        logger_.report("yolo", YoloTrace::InferenceCompleted);

        DetectionResult result {
            frame.sequence,
            frame.frame_id,
            std::move(detections)
        };

        const std::string result_json = to_json(result);

        bus_ -> publish(yolo_detections, std::move(result_json));
        logger_.report("yolo", YoloTrace::DetectionPublished);
    } catch(const std::exception& e) {
        logger_.report("yolo", YoloError::DetectionPublishFailed, e.what());
    }
}

std::string YoloComponent::to_json(const DetectionResult &result) const
{
    nlohmann::json json;

    json["frame_sequence"] = result.frame_sequence;
    json["frame_id"] = result.frame_id;
    json["detections"] = nlohmann::json::array();

    for (const Detection& detection : result.detections) {
        json["detections"].push_back({
            {"class_id", detection.class_id},
            {"class_name", detection.class_name},
            {"confidence", detection.confidence},
            {"bbox", {
                {"x1", detection.x1},
                {"y1", detection.y1},
                {"x2", detection.x2},
                {"y2", detection.y2}
            }}
        });
    }

    return json.dump();
}

}
