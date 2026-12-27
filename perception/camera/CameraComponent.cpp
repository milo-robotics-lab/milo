#include "CameraComponent.h"
#include "CameraFrame.h"
#include "perception/camera/types/CameraLog.h"

#include <opencv2/imgproc.hpp>

#include <chrono>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

namespace milo {

CameraComponent::CameraComponent(
    std::string source, 
    std::string frame_id,
    LoggerManager& logger
) : camera_(std::move(source), logger), frame_id_(std::move(frame_id)), logger_(logger)
{
}

CameraComponent::~CameraComponent()
{
    stop();
}

void CameraComponent::start(Bus &bus)
{
    if (running_.load() || capture_thread_.joinable())
    {
        throw std::logic_error("Camera component already started.");
    }
    if (!camera_.open())
    {
        throw std::runtime_error("Failed to open camera");
    }

    bus_ = &bus;
    running_.store(true);
    try {
        capture_thread_ = std::thread(
            &CameraComponent::capture_loop, this
        );
    } catch (...) {
        running_.store(false);
        bus_ = nullptr;
        camera_.close();
        logger_.report("camera_component", CameraError::ThreadStartFailed, "no exception message");
        throw;
    }
}

void CameraComponent::stop() noexcept
{
    if (!capture_thread_.joinable() && bus_ == nullptr)
    {
        return;
    }
    running_.store(false);

    if (capture_thread_.joinable()) {
        capture_thread_.join();
    }

    try {
        camera_.close();
        logger_.report("camera_component", CameraInfo::CaptureStopped, "Camera Component stopped.");
    } catch(...) {

    }

    bus_ = nullptr;
}

void CameraComponent::capture_loop()
{
    logger_.report("camera_component", CameraInfo::CaptureStarted, "Capture loop thread started");
    try {
        int empty_count = 0;
        while(running_.load()) 
        {
            cv::Mat frame;
            const CameraReadResult result = camera_.read(frame);
            if (result == CameraReadResult::ReadFailed) 
            {
                break;
            }
            else if (result == CameraReadResult::EmptyFrame)
            {
                if (++empty_count >= kMaxEmptyFrames)
                {
                    break;
                }
                continue;
            }
            empty_count = 0;

            cv::Mat rgb;
            cv::cvtColor(frame, rgb, cv::COLOR_BGR2RGB);

            if (!rgb.isContinuous()) {
                rgb = rgb.clone();
            }

            auto pixels = std::make_shared<std::vector<std::uint8_t>>(
                rgb.data,
                rgb.data + rgb.total() * rgb.elemSize()
            );
            CameraFrame camera_frame{
                sequence_++,
                std::chrono::steady_clock::now(),
                frame_id_,
                static_cast<unsigned>(rgb.cols),
                static_cast<unsigned>(rgb.rows),
                static_cast<unsigned>(rgb.step[0]),
                std::move(pixels)
            };

            if (!running_.load())
            {
                break;
            }
            logger_.report("camera_component", CameraTrace::FramePublished);
            bus_ -> publish(camera_frames, camera_frame);
        }
    } catch (const std::exception& e) {
        logger_.report("camera_component", CameraCritical::CameraThreadCrashed, e.what());
    }
    
    running_.store(false);
}

}
