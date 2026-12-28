#include "MiloStaticTransforms.h"
#include <memory>

int main(int argc, char** argv) {
    rclcpp::init(argc, argv);
    auto frames = std::make_shared<rclcpp::Node>("milo_static_transforms");
    tf2_ros::StaticTransformBroadcaster broadcaster(frames);
    milo::publishFrames(*frames, broadcaster);
    rclcpp::spin(frames);
    rclcpp::shutdown();
}
