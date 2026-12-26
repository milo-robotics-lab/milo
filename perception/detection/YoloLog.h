#pragma once

#include "common/logging/LogConfig.h"

namespace milo {

// TRACE
enum class YoloTrace {
    FrameReceived,
    InferenceCompleted,
    DetectionPublished,
    NoDetections,
};

// DEBUG
enum class YoloDebug {
    SubscriptionStarting,
    SubscriptionStopping,
    ModelLoading,
    PreprocessingStarted,
    PostprocessingStarted
};

// INFO
enum class YoloInfo {
    SubscriptionStarted,
    SubscriptionStopped,
    ModelLoaded,
    InferenceStarted,
    InferenceStopped
};

// WARNING
enum class YoloWarning {
    EmptyFrame,
    FrameDropped,
    LowFPS,
    HighInferenceLatency,
    InvalidFrameSize
};

// ERROR
enum class YoloError {
    SubscriptionFailed,
    SubscriptionStopFailed,
    ModelLoadFailed,
    InvalidModel,
    PreprocessingFailed,
    InferenceFailed,
    PostprocessingFailed,
    DetectionPublishFailed,
    InvalidFrameFormat
};

// CRITICAL
enum class YoloCritical {
    InferenceEngineFailure,
    GPUOutOfMemory,
    YoloUnrecoverableFailure
};

// All YOLO log codes in one configuration map
inline const LogConfigMap YoloLogConfigs = {

    // ===== TRACE =====
    {YoloTrace::FrameReceived,
        {spdlog::level::trace, "YOLO frame received"}},

    {YoloTrace::InferenceCompleted,
        {spdlog::level::trace, "YOLO inference completed"}},

    {YoloTrace::DetectionPublished,
        {spdlog::level::trace, "YOLO detections published"}},
    
    {YoloTrace::NoDetections,
        {spdlog::level::trace, "YOLO detected no objects"}},

    // ===== DEBUG =====
    {YoloDebug::SubscriptionStarting,
        {spdlog::level::debug,
         "Starting camera frame subscription"}},

    {YoloDebug::SubscriptionStopping,
        {spdlog::level::debug,
         "Stopping camera frame subscription"}},

    {YoloDebug::ModelLoading,
        {spdlog::level::debug, "Loading YOLO model"}},

    {YoloDebug::PreprocessingStarted,
        {spdlog::level::debug,
         "YOLO preprocessing started"}},

    {YoloDebug::PostprocessingStarted,
        {spdlog::level::debug,
         "YOLO postprocessing started"}},

    // ===== INFO =====
    {YoloInfo::SubscriptionStarted,
        {spdlog::level::info,
         "YOLO subscribed to camera frames"}},

    {YoloInfo::SubscriptionStopped,
        {spdlog::level::info,
         "YOLO unsubscribed from camera frames"}},

    {YoloInfo::ModelLoaded,
        {spdlog::level::info,
         "YOLO model loaded successfully"}},

    {YoloInfo::InferenceStarted,
        {spdlog::level::info,
         "YOLO inference started"}},

    {YoloInfo::InferenceStopped,
        {spdlog::level::info,
         "YOLO inference stopped"}},

    // ===== WARNING =====
    {YoloWarning::EmptyFrame,
        {spdlog::level::warn,
         "YOLO received an empty frame"}},

    {YoloWarning::FrameDropped,
        {spdlog::level::warn,
         "YOLO frame dropped"}},

    {YoloWarning::LowFPS,
        {spdlog::level::warn,
         "YOLO inference FPS below expected threshold"}},

    {YoloWarning::HighInferenceLatency,
        {spdlog::level::warn,
         "YOLO inference latency exceeded threshold"}},

    {YoloWarning::InvalidFrameSize,
        {spdlog::level::warn,
         "YOLO received an unexpected frame size"}},

    // ===== ERROR =====
    {YoloError::SubscriptionFailed,
        {spdlog::level::err,
         "Failed to subscribe to camera frames"}},

    {YoloError::SubscriptionStopFailed,
        {spdlog::level::err,
         "Failed to stop subscription"}},

    {YoloError::ModelLoadFailed,
        {spdlog::level::err,
         "Failed to load YOLO model"}},

    {YoloError::InvalidModel,
        {spdlog::level::err,
         "YOLO model is invalid or incompatible"}},

    {YoloError::PreprocessingFailed,
        {spdlog::level::err,
         "YOLO preprocessing failed"}},

    {YoloError::InferenceFailed,
        {spdlog::level::err,
         "YOLO inference failed"}},

    {YoloError::PostprocessingFailed,
        {spdlog::level::err,
         "YOLO postprocessing failed"}},

    {YoloError::DetectionPublishFailed,
        {spdlog::level::err,
         "Failed to publish YOLO detections"}},

    {YoloError::InvalidFrameFormat,
        {spdlog::level::err,
         "YOLO received an invalid frame format"}},

    // ===== CRITICAL =====
    {YoloCritical::InferenceEngineFailure,
        {spdlog::level::critical,
         "YOLO inference engine failure"}},

    {YoloCritical::GPUOutOfMemory,
        {spdlog::level::critical,
         "GPU out of memory during YOLO inference"}},

    {YoloCritical::YoloUnrecoverableFailure,
        {spdlog::level::critical,
         "YOLO encountered an unrecoverable failure"}}
};

} // namespace milo
