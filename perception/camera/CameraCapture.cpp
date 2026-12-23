#include "CameraCapture.h"
#include "common/errors/CameraError.h"

namespace milo {

CameraCapture::CameraCapture(
    const std::string source, 
    LoggerComponent& logger
) : source_(std::move(source)), logger_(logger)
{
}

bool CameraCapture::open()
{
    close();

    if (source_ == "0")
    {
        logger_.report("camera_capture", CameraError::OpeningCamera);
        return capture_.open(0, cv::CAP_ANY);
    } else {
        logger_.report("camera_capture", CameraError::OpeningCamera, "Video Source");
        return capture_.open(source_, cv::CAP_ANY);
    }
}

bool CameraCapture::read(cv::Mat& frame)
{
    if (!capture_.isOpened()) {
        logger_.report("camera_capture", CameraError::NotOpened);
        throw std::runtime_error("Capture is not opened.");
    }

    if (!capture_.read(frame)) {
        logger_.report("camera_capture", CameraError::ReadFailed);
        return false;
    }

    if (frame.empty()) {
        logger_.report("camera_capture", CameraError::EmptyFrame);
        return false;
    }

    logger_.report("camera_capture", CameraError::FrameCaptured);
    return true;
}

void CameraCapture::close()
{
    if (!capture_.isOpened()) {
        return;
    }
    logger_.report("camera_capture", CameraError::ClosingCamera);
    capture_.release();
    logger_.report("camera_capture", CameraError::CameraClosed);
}

}