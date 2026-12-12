# Remap nodes publishers and use nav2_bringup to start a simulation test-bed for the fault injection experiments
# Without remapping would be: ros2 launch nav2_bringup tb3_simulation_launch.py headless:=False
# Usage: ros2 launch ./sim_launch.py

import os
from ament_index_python.packages import get_package_share_directory
from launch import LaunchDescription
from launch.actions import GroupAction, IncludeLaunchDescription
from launch.launch_description_sources import PythonLaunchDescriptionSource
from launch_ros.actions import SetRemap

# Remap Node @node publishing to @original_topic, to publish on @new_topic instead
# (node name, original_topic, new_topic)
# Get info using: ros2 node info + ros2 topic info -v
REMAPS = [
    # ("ros_gz_bridge", "/odom", "/odom_raw"),
    ("ros_gz_bridge", "/scan", "/scan_raw"),
    # ("ros_gz_bridge", "/tf", "/tf_raw"),
]

def generate_launch_description():
    bringup = get_package_share_directory("nav2_bringup")
    sim = IncludeLaunchDescription(
        PythonLaunchDescriptionSource(
            os.path.join(bringup, "launch", "tb3_simulation_launch.py")),
        launch_arguments={"headless": "False"}.items(),
    )
    return LaunchDescription([
        GroupAction([
            *[SetRemap(src=f"{node}:{old}", dst=new) for node, old, new in REMAPS],
            sim,
        ])
    ])