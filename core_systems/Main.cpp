#include "CameraDisplay.h"
#include "ComponentManager.h"
#include "UdpCameraReceiver.h"
#include "UdpImuReceiver.h"
#include "UdpLidarReceiver.h"
#include "Ros2Bridge.h"

#include <iostream>

int main() {
    try {
        milo::ComponentManager manager;
        auto display = std::make_unique<milo::CameraDisplay>();
        auto* ui = display.get();
        manager.add(std::move(display));
        manager.add(std::make_unique<milo::Ros2Bridge>());
        manager.add(std::make_unique<milo::UdpImuReceiver>());
        manager.add(std::make_unique<milo::UdpLidarReceiver>());
        manager.add(std::make_unique<milo::UdpCameraReceiver>());
        manager.start();
        return ui->run();
    } catch (const std::exception& error) {
        std::cerr << error.what() << std::endl;
        return 1;
    }
}
