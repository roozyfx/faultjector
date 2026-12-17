# Bring up the nav2 TurtleBot3 simulation with its producers remapped onto the
# scenario's source topics, plus the fault injector, driven through its
# lifecycle (configure -> activate) automatically.
#
# Usage:
#   ros2 launch faultjector sim_inject.launch.py scenario:=test_scene.yaml
#   ros2 launch faultjector sim_inject.launch.py scenario:=test_scene.yaml \
#       pass_through:=true headless:=true activate_delay:=10
#   ros2 launch faultjector sim_inject.launch.py scenario:=test_scene.yaml \
#       autostart:=false   # then: ros2 lifecycle set /injector_node configure ...
#
# For each injection in the scenario (topic, source), the node that publishes
# `topic` in the simulation is remapped to publish on `source` instead, so the
# injector sits between it and its subscribers:
#   producer --source--> injector_node --topic--> subscribers

import os
import sys

from ament_index_python.packages import get_package_share_directory
from launch import LaunchDescription
from launch.actions import (DeclareLaunchArgument, GroupAction,
                            IncludeLaunchDescription, LogInfo, OpaqueFunction)
from launch.launch_description_sources import PythonLaunchDescriptionSource
from launch.substitutions import LaunchConfiguration
from launch_ros.actions import SetRemap

sys.path.insert(0, os.path.dirname(__file__))
import injector_common  # noqa: E402

# The node publishing each topic in nav2_bringup's tb3_simulation_launch.py.
# Get info using: ros2 topic info -v <topic>
PRODUCERS = {
    "/scan": "ros_gz_bridge",
    "/odom": "ros_gz_bridge",
    "/tf": "ros_gz_bridge",  # only odom->base_footprint; others publish /tf too
    "/imu": "ros_gz_bridge",
    "/joint_states": "ros_gz_bridge",
    "/cmd_vel": "collision_monitor",
}


def launch_setup(context):
    scenario = injector_common.scenario_file(context)
    remaps = []
    for topic, source in injector_common.scenario_injections(scenario):
        node = PRODUCERS.get(topic)
        if node is None:
            raise RuntimeError(
                f"No known producer for {topic} in {scenario}; "
                f"add it to PRODUCERS in {__file__}")
        remaps.append((node, topic, source))

    sim = IncludeLaunchDescription(
        PythonLaunchDescriptionSource(os.path.join(
            get_package_share_directory("nav2_bringup"),
            "launch", "tb3_simulation_launch.py")),
        launch_arguments={
            "headless": LaunchConfiguration("headless"),
            "use_rviz": LaunchConfiguration("use_rviz"),
        }.items(),
    )

    return [
        *[LogInfo(msg=f"[sim_inject] remap {node}: {topic} -> {source}")
          for node, topic, source in remaps],
        GroupAction([
            *[SetRemap(src=f"{node}:{topic}", dst=source)
              for node, topic, source in remaps],
            sim,
        ]),
        *injector_common.injector_actions(context, scenario, "sim_inject"),
    ]


def generate_launch_description():
    return LaunchDescription([
        *injector_common.injector_launch_arguments(),
        DeclareLaunchArgument(
            "headless", default_value="False",
            description="Run the simulation without the Gazebo GUI"),
        DeclareLaunchArgument(
            "use_rviz", default_value="True", description="Start RViz"),
        OpaqueFunction(function=launch_setup),
    ])
