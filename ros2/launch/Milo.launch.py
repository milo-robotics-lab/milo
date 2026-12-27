"""Start MiloRos and optional viewers together."""

from pathlib import Path
from runpy import run_path

from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument, ExecuteProcess, OpaqueFunction, Shutdown
from launch.conditions import IfCondition
from launch.substitutions import LaunchConfiguration
from launch_ros.actions import Node


ROOT = Path(__file__).resolve().parents[2]


def start_milo(context):
    helper = run_path(str(Path(__file__).with_name("StaticTransformParameters.py")))
    parameters = helper["frame_parameters"](LaunchConfiguration("profile").perform(context))
    geometry = LaunchConfiguration("wheel_geometry").perform(context)
    if geometry:
        parameters["wheel_geometry"] = geometry
    return [Node(executable=str(ROOT / "build/ros2/MiloRos"),
                 parameters=[parameters], output="screen", on_exit=Shutdown())]


def generate_launch_description():
    return LaunchDescription([
        DeclareLaunchArgument("profile", default_value=str(ROOT / "build/simulation/TfFrames.json")),
        DeclareLaunchArgument("start_core_systems", default_value="true",
                              description="Start Core Systems with SDL. Integration tests supply their own bus and bridge."),
        DeclareLaunchArgument("rviz", default_value="false"),
        DeclareLaunchArgument("wheel_geometry", default_value=str(ROOT / "build/simulation/WheelGeometry.txt")),
        OpaqueFunction(function=start_milo),
        Node(package="rviz2", executable="rviz2", name="milo_rviz",
             arguments=["-d", str(ROOT / "ros2/config/Milo.rviz")],
             parameters=[{"use_sim_time": True}],
             condition=IfCondition(LaunchConfiguration("rviz")), output="screen"),
        ExecuteProcess(cmd=["./build/ros2/MiloCoreSystems"], cwd=str(ROOT),
                       condition=IfCondition(LaunchConfiguration("start_core_systems")),
                       output="screen", on_exit=Shutdown()),
    ])
