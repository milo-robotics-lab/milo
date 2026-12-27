"""Start MiloRos and the Core Systems application together."""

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
    return [Node(executable=str(ROOT / "build/ros2/MiloRos"),
                 parameters=[parameters], output="screen", on_exit=Shutdown())]


def generate_launch_description():
    return LaunchDescription([
        DeclareLaunchArgument("profile", default_value=str(ROOT / "build/simulation/TfFrames.json")),
        DeclareLaunchArgument("start_core_systems", default_value="true",
                              description="Start Core Systems with SDL. Integration tests supply their own bus and bridge."),
        OpaqueFunction(function=start_milo),
        ExecuteProcess(cmd=["./build/ros2/MiloCoreSystems"], cwd=str(ROOT),
                       condition=IfCondition(LaunchConfiguration("start_core_systems")),
                       output="screen", on_exit=Shutdown()),
    ])
