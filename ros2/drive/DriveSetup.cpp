#include "DriveSetup.h"
#include "DriveArbiterController.h"
#include <controller_manager_msgs/srv/switch_controller.hpp>
#include <future>

namespace milo {
namespace {
using Result = controller_interface::return_type;

// Isaac supplies an in-process SystemInterface instead of a hardware plugin from a URDF.
class IsaacResources final : public hardware_interface::ResourceManager {
public:
    IsaacResources(rclcpp::Executor::SharedPtr executor, rclcpp::Node& host, DriveCycle& cycle)
        : ResourceManager(host.get_clock(), host.get_logger()) {
        hardware_interface::HardwareComponentParams params{};
        params.executor = executor;
        params.clock = host.get_clock();
        params.logger = host.get_logger();
        auto& info = params.hardware_info;
        info.name = "IsaacWheels";
        info.type = "system";
        for (const auto* name : {"left_wheel", "right_wheel"}) {
            hardware_interface::ComponentInfo joint{};
            joint.name = name;
            joint.type = "joint";
            joint.state_interfaces.push_back({"position"});
            joint.command_interfaces.push_back({"velocity"});
            info.joints.push_back(joint);
        }
        import_component(std::make_unique<IsaacWheelSystem>(cycle), params);
        if (!get_components_status().count(info.name))
            throw std::runtime_error("Cannot register Isaac wheels");
        components_are_loaded_and_initialized_ = true;
    }
};
} // namespace

std::shared_ptr<controller_manager::ControllerManager> createDriveManager(
    rclcpp::Executor::SharedPtr executor, rclcpp::Node& host, WheelGeometry geometry, DriveCycle& cycle) {
    geometry.validate();
    auto options = controller_manager::get_cm_node_options();
    options.use_global_arguments(false).parameter_overrides({
        {"update_rate", 60}, {"use_sim_time", true},
        {"milo_drive.node_options_args", std::vector<std::string>{
            "--ros-args", "-r", "/milo_drive/odom:=/wheel/odometry",
            "-p", "left_wheel_names:=[left_wheel]", "-p", "right_wheel_names:=[right_wheel]",
            "-p", "wheel_radius:=" + std::to_string(geometry.radius_m),
            "-p", "wheel_separation:=" + std::to_string(geometry.track_m),
            "-p", "position_feedback:=true", "-p", "open_loop:=false",
            "-p", "enable_odom_tf:=false", "-p", "publish_rate:=60.0",
            // Initial simulation variances for forward/lateral speed and yaw rate.
            "-p", "twist_covariance_diagonal:=[0.0004,0.0004,0.0,0.0,0.0,0.0025]",
            "-p", "velocity_rolling_window_size:=1"}}});
    auto manager = std::make_shared<controller_manager::ControllerManager>(
        std::make_unique<IsaacResources>(executor, host, cycle), executor, "controller_manager", "", options);
    if (!manager->load_controller("milo_drive", "diff_drive_controller/DiffDriveController") ||
        manager->configure_controller("milo_drive") != Result::OK ||
        !manager->add_controller(std::make_shared<DriveArbiterController>(cycle),
                                 "milo_arbiter", "milo/DriveArbiterController") ||
        manager->configure_controller("milo_arbiter") != Result::OK)
        throw std::runtime_error("Cannot configure Milo's drive controllers");
    executor->add_node(manager);
    return manager;
}

void activateDrive(controller_manager::ControllerManager& manager) {
    using namespace std::chrono_literals;
    const auto period = rclcpp::Duration::from_seconds(1.0 / manager.get_update_rate());
    manager.read(manager.now(), period);
    // The blocking switch completes at a controller manager update boundary.
    auto activation = std::async(std::launch::async, [&manager] {
        return manager.switch_controller({"milo_drive", "milo_arbiter"}, {},
            controller_manager_msgs::srv::SwitchController::Request::STRICT, true,
            rclcpp::Duration::from_seconds(2));
    });
    while (activation.wait_for(1ms) != std::future_status::ready)
        manager.update(manager.now(), period);
    if (activation.get() != Result::OK) throw std::runtime_error("Cannot activate Milo drive");
}

} // namespace milo
