#pragma once

#include "ComponentInterface.h"
#include "Subscription.h"
#include <memory>

namespace rclcpp { class Node; class Context; }

namespace milo {

class Ros2Bridge final : public ComponentInterface {
public:
    ~Ros2Bridge() override { stop(); }
    void start(Bus& bus) override;
    void stop() noexcept override;

private:
    std::shared_ptr<rclcpp::Context> context_;
    std::shared_ptr<rclcpp::Node> node_;
    Subscription scans_, inertial_, wheels_;
};

} // namespace milo
