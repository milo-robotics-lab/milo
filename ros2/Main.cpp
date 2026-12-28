#include "RosRuntime.h"
#include "MiloStaticTransforms.h"
#include <csignal>
#include <fstream>

namespace {
volatile std::sig_atomic_t stopping = 0;
void requestStop(int) { stopping = 1; }
}

int main(int argc, char** argv) {
    // Finish the current control cycle and destroy the manager before ROS context shutdown.
    std::signal(SIGINT, requestStop);
    std::signal(SIGTERM, requestStop);
    rclcpp::init(argc, argv, rclcpp::InitOptions(), rclcpp::SignalHandlerOptions::None);
    auto frames = std::make_shared<rclcpp::Node>("milo_static_transforms");
    tf2_ros::StaticTransformBroadcaster broadcaster(frames);
    milo::publishFrames(*frames, broadcaster);

    auto executor = std::make_shared<rclcpp::executors::SingleThreadedExecutor>();
    executor->add_node(frames);
    std::unique_ptr<milo::RosRuntime> runtime;
    const auto path = frames->declare_parameter<std::string>("wheel_geometry", "");
    if (!path.empty()) {
        milo::WheelGeometry geometry{};
        if (!(std::ifstream(path) >> geometry.radius_m >> geometry.track_m))
            throw std::runtime_error("Generate WheelGeometry.txt with MiloSimModel.py first");
        runtime = std::make_unique<milo::RosRuntime>(executor, geometry, std::make_shared<milo::IsaacDrive>());
    }
    while (!stopping && rclcpp::ok()) executor->spin_once(std::chrono::milliseconds(20));
    runtime.reset();
    rclcpp::shutdown();
}
