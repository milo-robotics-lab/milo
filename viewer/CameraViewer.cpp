#include "CameraDisplay.h"
#include "ComponentManager.h"
#include "UdpCameraReceiver.h"
#include "UdpImuReceiver.h"
#include "UdpLidarReceiver.h"
#ifdef MILO_ROS2
#include "Ros2Bridge.h"
#endif

#include "DriveManager.h"
#include "SimulatedMotorDriver.h"
#include <fstream>
#include <iostream>

int main(int argc, char** argv) {
    try {
        milo::ComponentManager manager;
        const bool drive = argc == 2 && std::string(argv[1]) == "--drive";
        if (argc != 1 && !drive) throw std::invalid_argument("Usage: CameraViewer [--drive]");
        auto display = std::make_unique<milo::CameraDisplay>(drive);
        auto* ui = display.get();
        manager.add(std::move(display));
        if (drive) {
#ifdef MILO_ROS2
            manager.add(std::make_unique<milo::Ros2Bridge>());
#endif
            milo::WheelGeometry geometry{};
            if (!(std::ifstream("build/simulation/WheelGeometry.txt") >> geometry.radius_m >> geometry.track_m))
                throw std::runtime_error("Generate the scene with simulation/MiloSimModel.py first");
            manager.add(std::make_unique<milo::SimulatedMotorDriver>(geometry));
            manager.add(std::make_unique<milo::DriveManager>(geometry));
            manager.add(std::make_unique<milo::UdpImuReceiver>());
            manager.add(std::make_unique<milo::UdpLidarReceiver>());
        }
        manager.add(std::make_unique<milo::UdpCameraReceiver>());
        manager.start();
        return ui->run();
    } catch (const std::exception& error) {
        std::cerr << error.what() << std::endl;
        return 1;
    }
}
