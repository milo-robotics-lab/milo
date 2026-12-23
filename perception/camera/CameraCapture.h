#pragma once

#include "common/logging/LoggerManager.h"
#include <opencv2/opencv.hpp>
#include <string>

namespace milo {

class CameraCapture {
public:
    explicit CameraCapture(const std::string source, LoggerManager& logger);

    bool open();
    bool read(cv::Mat& frame);
    void close();
private:
    std::string source_;
    cv::VideoCapture capture_;

    LoggerManager& logger_;
};

}