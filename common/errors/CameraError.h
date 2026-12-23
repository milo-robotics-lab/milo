#pragma once
#include "ErrorConfig.h"

namespace milo {

enum class CameraError {
    // TRACE
    FrameCaptured,
    FramePublished,

    // DEBUG
    OpeningCamera,
    ClosingCamera,
    FrameConversionStarted,
    FrameConversionCompleted,
    CameraReconnectAttempt,

    // INFO
    CameraOpened,
    CameraClosed,
    CaptureStarted,
    CaptureStopped,
    CameraReconnected,

    // WARNING
    EmptyFrame,
    FrameDropped,
    LowFPS,
    HighCaptureLatency,
    UnsupportedResolution,
    UnsupportedFPS,
    CameraDisconnected,
    CameraReadTimeout,

    // ERROR
    InvalidSource,
    OpenFailed,
    NotOpened,
    ReadFailed,
    FrameConversionFailed,
    FramePublishFailed,
    CameraReconnectFailed,
    InvalidFrameFormat,
    InvalidFrameDimensions,
    ThreadStartFailed,

    // CRITICAL
    CameraInitializationFailed,
    CameraThreadCrashed,
    CameraUnrecoverableFailure
};

inline const ErrorConfigMap CameraErrorConfigs = {

    // ===== TRACE =====

    {CameraError::FrameCaptured,
        {spdlog::level::trace,
         "Camera frame captured", false}},

    {CameraError::FramePublished,
        {spdlog::level::trace,
         "Camera frame published", false}},


    // ===== DEBUG =====

    {CameraError::OpeningCamera,
        {spdlog::level::debug,
         "Opening camera", false}},

    {CameraError::ClosingCamera,
        {spdlog::level::debug,
         "Closing camera", false}},

    {CameraError::FrameConversionStarted,
        {spdlog::level::debug,
         "Starting frame conversion", false}},

    {CameraError::FrameConversionCompleted,
        {spdlog::level::debug,
         "Frame conversion completed", false}},

    {CameraError::CameraReconnectAttempt,
        {spdlog::level::debug,
         "Attempting to reconnect camera", false}},


    // ===== INFO =====

    {CameraError::CameraOpened,
        {spdlog::level::info,
         "Camera opened successfully", false}},

    {CameraError::CameraClosed,
        {spdlog::level::info,
         "Camera closed successfully", false}},

    {CameraError::CaptureStarted,
        {spdlog::level::info,
         "Camera capture started", false}},

    {CameraError::CaptureStopped,
        {spdlog::level::info,
         "Camera capture stopped", false}},

    {CameraError::CameraReconnected,
        {spdlog::level::info,
         "Camera reconnected successfully", true}},


    // ===== WARNING =====

    {CameraError::EmptyFrame,
        {spdlog::level::warn,
         "Camera returned an empty frame", false}},

    {CameraError::FrameDropped,
        {spdlog::level::warn,
         "Camera frame dropped", false}},

    {CameraError::LowFPS,
        {spdlog::level::warn,
         "Camera FPS below expected threshold", false}},

    {CameraError::HighCaptureLatency,
        {spdlog::level::warn,
         "Camera capture latency exceeded threshold", false}},

    {CameraError::UnsupportedResolution,
        {spdlog::level::warn,
         "Requested camera resolution is unsupported", false}},

    {CameraError::UnsupportedFPS,
        {spdlog::level::warn,
         "Requested camera FPS is unsupported", false}},

    {CameraError::CameraDisconnected,
        {spdlog::level::warn,
         "Camera disconnected", true}},

    {CameraError::CameraReadTimeout,
        {spdlog::level::warn,
         "Camera frame read timed out", true}},


    // ===== ERROR =====

    {CameraError::InvalidSource,
        {spdlog::level::err,
         "Invalid camera source", true}},

    {CameraError::OpenFailed,
        {spdlog::level::err,
         "Failed to open camera", true}},

    {CameraError::NotOpened,
        {spdlog::level::err,
         "Camera is not opened", false}},

    {CameraError::ReadFailed,
        {spdlog::level::err,
         "Failed to read camera frame", false}},

    {CameraError::FrameConversionFailed,
        {spdlog::level::err,
         "Failed to convert camera frame", false}},

    {CameraError::FramePublishFailed,
        {spdlog::level::err,
         "Failed to publish camera frame", true}},

    {CameraError::CameraReconnectFailed,
        {spdlog::level::err,
         "Failed to reconnect camera", true}},

    {CameraError::InvalidFrameFormat,
        {spdlog::level::err,
         "Invalid camera frame format", false}},

    {CameraError::InvalidFrameDimensions,
        {spdlog::level::err,
         "Invalid camera frame dimensions", false}},

    {CameraError::ThreadStartFailed,
        {spdlog::level::err,
         "Failed to start camera capture thread", true}},


    // ===== CRITICAL =====

    {CameraError::CameraInitializationFailed,
        {spdlog::level::critical,
         "Camera initialization failed", true}},

    {CameraError::CameraThreadCrashed,
        {spdlog::level::critical,
         "Camera capture thread terminated unexpectedly", true}},

    {CameraError::CameraUnrecoverableFailure,
        {spdlog::level::critical,
         "Camera encountered an unrecoverable failure", true}}
};

}