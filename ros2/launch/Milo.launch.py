"""Start MiloRos and optional viewers together."""

from pathlib import Path
from runpy import run_path

from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument, ExecuteProcess, OpaqueFunction, Shutdown
from launch.conditions import IfCondition
from launch.substitutions import LaunchConfiguration
from launch_ros.actions import Node


ROOT = Path(__file__).resolve().parents[2]


def stop_group(event, context):
    if not context.is_shutdown:
        return [Shutdown(reason="Milo process exited")]


def start_milo(context):
    helper = run_path(str(Path(__file__).with_name("StaticTransformParameters.py")))
    parameters = helper["frame_parameters"](LaunchConfiguration("profile").perform(context))
    geometry = LaunchConfiguration("wheel_geometry").perform(context)
    if geometry:
        parameters["wheel_geometry"] = geometry
    actions = [Node(executable=str(ROOT / "build/ros2/MiloRos"),
                    parameters=[parameters], output="screen", on_exit=stop_group)]
    actions.extend(navigation())
    if IfCondition(LaunchConfiguration("rviz")).evaluate(context):
        arguments = ["-d", str(ROOT / "ros2/config/Milo.rviz")]
        actions.append(Node(package="rviz2", executable="rviz2", name="milo_rviz",
                            arguments=arguments, parameters=[{"use_sim_time": True}], output="screen"))
    return actions


def navigation():
    from ament_index_python.packages import get_package_share_directory
    defaults = Path(get_package_share_directory("slam_toolbox")) / "config/mapper_params_online_async.yaml"
    actions = [Node(
        package="slam_toolbox", executable="async_slam_toolbox_node", name="slam_toolbox",
        parameters=[defaults, {"use_sim_time": True, "base_frame": "base_link", "scan_topic": "/scan",
                               "max_laser_range": 12.0, "map_update_interval": 1.0,
                               "minimum_travel_distance": 0.1, "minimum_travel_heading": 0.1,
                               "minimum_time_interval": 0.1}], output="screen")]
    names = ["slam_toolbox"]
    config = ROOT / "ros2/config/Navigation.yaml"
    for package, name in [
        ("nav2_controller", "controller_server"),
        ("nav2_planner", "planner_server"),
        ("nav2_behaviors", "behavior_server"),
        ("nav2_bt_navigator", "bt_navigator"),
    ]:
        names.append(name)
        actions.append(Node(
            package=package, executable=name, name=name, parameters=[config, {"use_sim_time": True}],
            remappings=[("cmd_vel", "/nav2/cmd_vel"), ("odom", "/odometry/filtered"),
                        ("goal_pose", "/nav2/unused_goal_pose")], output="screen"))
    # A paused Isaac clock can stop server heartbeats indefinitely.
    actions.append(Node(
        package="nav2_lifecycle_manager", executable="lifecycle_manager", name="navigation_lifecycle",
        parameters=[{"use_sim_time": True, "autostart": True, "bond_timeout": 0.0,
                     "node_names": names}], output="screen"))
    return actions


def generate_launch_description():
    return LaunchDescription([
        DeclareLaunchArgument("profile", default_value=str(ROOT / "build/simulation/TfFrames.json")),
        DeclareLaunchArgument("start_core_systems", default_value="true",
                              description="Start Core Systems with SDL. Integration tests supply their own bus and bridge."),
        DeclareLaunchArgument("rviz", default_value="false"),
        DeclareLaunchArgument("wheel_geometry", default_value=str(ROOT / "build/simulation/WheelGeometry.txt")),
        OpaqueFunction(function=start_milo),
        ExecuteProcess(cmd=["./build/ros2/MiloCoreSystems"], cwd=str(ROOT),
                       condition=IfCondition(LaunchConfiguration("start_core_systems")),
                       output="screen", on_exit=stop_group),
    ])
