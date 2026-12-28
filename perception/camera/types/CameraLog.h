#pragma once

#include "common/logging/LogConfig.h"

namespace milo {

// TRACE
enum class CameraTrace {
    FrameCaptured,
    FramePublished
};

// DEBUG
enum class CameraDebug {
    OpeningCamera,
    ClosingCamera,
    FrameConversionStarted,
    FrameConversionCompleted,
    CameraReconnectAttempt
};

// INFO
enum class CameraInfo {
    CameraOpened,
    CameraClosed,
    CaptureStarted,
    CaptureStopped,
    CameraReconnected
};

// WARNING
enum class CameraWarning {
    EmptyFrame,
    FrameDropped,
    LowFPS,
    HighCaptureLatency,
    UnsupportedResolution,
    UnsupportedFPS,
    CameraDisconnected,
    CameraReadTimeout
};

// ERROR
enum class CameraError {
    InvalidSource,
    OpenFailed,
    NotOpened,
    ReadFailed,
    FrameConversionFailed,
    FramePublishFailed,
    CameraReconnectFailed,
    InvalidFrameFormat,
    InvalidFrameDimensions,
    ThreadStartFailed
};

// CRITICAL
enum class CameraCritical {
    CameraInitializationFailed,
    CameraThreadCrashed,
    CameraUnrecoverableFailure
};

// All log codes in one configuration map
inline const LogConfigMap CameraLogConfigs = {

    // TRACE
    {CameraTrace::FrameCaptured,
        {spdlog::level::trace, "Camera frame captured"}},

    {CameraTrace::FramePublished,
        {spdlog::level::trace, "Camera frame published"}},

    // DEBUG
    {CameraDebug::OpeningCamera,
        {spdlog::level::debug, "Opening camera"}},

    {CameraDebug::ClosingCamera,
        {spdlog::level::debug, "Closing camera"}},

    {CameraDebug::FrameConversionStarted,
        {spdlog::level::debug, "Starting frame conversion"}},

    {CameraDebug::FrameConversionCompleted,
        {spdlog::level::debug, "Frame conversion completed"}},

    {CameraDebug::CameraReconnectAttempt,
        {spdlog::level::debug, "Attempting to reconnect camera"}},

    // INFO
    {CameraInfo::CameraOpened,
        {spdlog::level::info, "Camera opened successfully"}},

    {CameraInfo::CameraClosed,
        {spdlog::level::info, "Camera closed successfully"}},

    {CameraInfo::CaptureStarted,
        {spdlog::level::info, "Camera capture started"}},

    {CameraInfo::CaptureStopped,
        {spdlog::level::info, "Camera capture stopped"}},

    {CameraInfo::CameraReconnected,
        {spdlog::level::info, "Camera reconnected successfully"}},

    // WARNING
    {CameraWarning::EmptyFrame,
        {spdlog::level::warn, "Camera returned an empty frame"}},

    {CameraWarning::FrameDropped,
        {spdlog::level::warn, "Camera frame dropped"}},

    {CameraWarning::LowFPS,
        {spdlog::level::warn, "Camera FPS below expected threshold"}},

    {CameraWarning::HighCaptureLatency,
        {spdlog::level::warn, "Camera capture latency exceeded threshold"}},

    {CameraWarning::UnsupportedResolution,
        {spdlog::level::warn, "Requested camera resolution is unsupported"}},

    {CameraWarning::UnsupportedFPS,
        {spdlog::level::warn, "Requested camera FPS is unsupported"}},

    {CameraWarning::CameraDisconnected,
        {spdlog::level::warn, "Camera disconnected"}},

    {CameraWarning::CameraReadTimeout,
        {spdlog::level::warn, "Camera frame read timed out"}},

    // ERROR
    {CameraError::InvalidSource,
        {spdlog::level::err, "Invalid camera source"}},

    {CameraError::OpenFailed,
        {spdlog::level::err, "Failed to open camera"}},

    {CameraError::NotOpened,
        {spdlog::level::err, "Camera is not opened"}},

    {CameraError::ReadFailed,
        {spdlog::level::err, "Failed to read camera frame"}},

    {CameraError::FrameConversionFailed,
        {spdlog::level::err, "Failed to convert camera frame"}},

    {CameraError::FramePublishFailed,
        {spdlog::level::err, "Failed to publish camera frame"}},

    {CameraError::CameraReconnectFailed,
        {spdlog::level::err, "Failed to reconnect camera"}},

    {CameraError::InvalidFrameFormat,
        {spdlog::level::err, "Invalid camera frame format"}},

    {CameraError::InvalidFrameDimensions,
        {spdlog::level::err, "Invalid camera frame dimensions"}},

    {CameraError::ThreadStartFailed,
        {spdlog::level::err, "Failed to start camera capture thread"}},

    // CRITICAL
    {CameraCritical::CameraInitializationFailed,
        {spdlog::level::critical, "Camera initialization failed"}},

    {CameraCritical::CameraThreadCrashed,
        {spdlog::level::critical, "Camera capture thread terminated unexpectedly"}},

    {CameraCritical::CameraUnrecoverableFailure,
        {spdlog::level::critical, "Camera encountered an unrecoverable failure"}}
};

} // namespace milo
