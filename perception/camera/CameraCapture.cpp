#include "CameraCapture.h"
#include "perception/camera/types/CameraLog.h"

namespace milo {

CameraCapture::CameraCapture(
    const std::string source, 
    LoggerManager& logger
) : source_(std::move(source)), logger_(logger)
{
}

bool CameraCapture::open()
{
    close();

    if (source_ == "0")
    {
        logger_.report("camera_capture", CameraDebug::OpeningCamera);
        return capture_.open(0, cv::CAP_ANY);
    } else {
        logger_.report("camera_capture", CameraDebug::OpeningCamera, "Video Source");
        return capture_.open(source_, cv::CAP_ANY);
    }
}

CameraReadResult CameraCapture::read(cv::Mat& frame)
{
    if (!capture_.isOpened()) {
        logger_.report("camera_capture", CameraError::NotOpened);
        throw std::runtime_error("Capture is not opened.");
    }

    if (!capture_.read(frame)) {
        logger_.report("camera_capture", CameraError::ReadFailed);
        return CameraReadResult::ReadFailed;
    }

    if (frame.empty()) {
        logger_.report("camera_capture", CameraWarning::EmptyFrame);
        return CameraReadResult::EmptyFrame;
    }

    logger_.report("camera_capture", CameraTrace::FrameCaptured);
    return CameraReadResult::Success;
}

void CameraCapture::close()
{
    if (!capture_.isOpened()) {
        return;
    }
    logger_.report("camera_capture", CameraDebug::ClosingCamera);
    capture_.release();
    logger_.report("camera_capture", CameraInfo::CameraClosed);
}

}