# Minimal faultjector test bed: turtlesim, with its velocity commands passing
# through the fault injector. Commands come from a file (cmd_vel_player), and
# optionally from the keyboard (turtle_teleop_key).
#
# Usage:
#   ros2 launch faultjector turtlesim_inject.launch.py
#   ros2 launch faultjector turtlesim_inject.launch.py \
#       scenario:=my_scenario.yaml commands:=my_commands.yaml
#   ros2 launch faultjector turtlesim_inject.launch.py teleop:=true
#
# For each injection in the scenario (topic, source), the command publishers
# are remapped from `topic` to `source`:
#   cmd_vel_player / turtle_teleop_key --source--> injector_node
#       --topic (/turtle1/cmd_vel)--> turtlesim

import os
import sys

from ament_index_python.packages import get_package_share_directory
from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument, LogInfo, OpaqueFunction
from launch.conditions import IfCondition
from launch.substitutions import LaunchConfiguration
from launch_ros.actions import Node

sys.path.insert(0, os.path.dirname(__file__))
import injector_common  # noqa: E402

CONFIG_DIR = os.path.join(
    get_package_share_directory("faultjector"), "config", "turtlesim")


def launch_setup(context):
    scenario = injector_common.scenario_file(context)
    remaps = injector_common.scenario_injections(scenario)
    commands = os.path.abspath(os.path.expanduser(
        LaunchConfiguration("commands").perform(context)))
    if not os.path.isfile(commands):
        raise RuntimeError(f"Commands file not found: {commands}")

    return [
        *[LogInfo(msg=f"[turtlesim_inject] remap {topic} -> {source}")
          for topic, source in remaps],
        LogInfo(msg=f"[turtlesim_inject] commands: {commands}"),
        Node(package="turtlesim", executable="turtlesim_node",
             name="turtlesim", output="screen"),
        # Starts playing once injector_node subscribes, i.e. once it is active
        Node(package="faultjector", executable="cmd_vel_publisher",
             name="cmd_vel_publisher", arguments=[commands], remappings=remaps,
             output="screen"),
        # Needs a terminal of its own for keyboard input
        Node(package="turtlesim", executable="turtle_teleop_key",
             name="teleop", remappings=remaps, output="screen",
             prefix=LaunchConfiguration("teleop_terminal"),
             condition=IfCondition(LaunchConfiguration("teleop"))),
        *injector_common.injector_actions(context, scenario,
                                          "turtlesim_inject"),
    ]


def generate_launch_description():
    return LaunchDescription([
        *injector_common.injector_launch_arguments(
            scenario_default=os.path.join(CONFIG_DIR, "scenario.yaml")),
        DeclareLaunchArgument(
            "commands", default_value=os.path.join(CONFIG_DIR, "commands.yaml"),
            description="Twist commands file played by cmd_vel_publisher"),
        DeclareLaunchArgument(
            "teleop", default_value="false",
            description="Also start turtle_teleop_key"),
        DeclareLaunchArgument(
            "teleop_terminal", default_value="xterm -e",
            description="Terminal to run turtle_teleop_key in"),
        OpaqueFunction(function=launch_setup),
    ])
