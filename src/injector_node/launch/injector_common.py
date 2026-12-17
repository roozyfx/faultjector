# Shared by the faultjector launch files: reads a scenario's injections and
# starts injector_node, driving it through configure -> activate.
# Not a launch file itself. Launch files in this directory import it with:
#   sys.path.insert(0, os.path.dirname(__file__))
#   import injector_common

import os
import time

import yaml
from launch.actions import (DeclareLaunchArgument, EmitEvent, LogInfo,
                            OpaqueFunction, RegisterEventHandler, TimerAction)
from launch.conditions import IfCondition
from launch.event_handlers import OnProcessStart
from launch.events import matches_action
from launch.substitutions import LaunchConfiguration
from launch_ros.actions import LifecycleNode
from launch_ros.event_handlers import OnStateTransition
from launch_ros.events.lifecycle import ChangeState
from lifecycle_msgs.msg import Transition

CONFIGURE_RETRY_PERIOD = 2.0  # seconds between configure attempts


def injector_launch_arguments(scenario_default=None):
    """The launch arguments read by injector_actions()."""
    scenario = {"default_value": scenario_default} if scenario_default else {}
    return [
        DeclareLaunchArgument(
            "scenario", description="Scenario YAML file for injector_node",
            **scenario),
        DeclareLaunchArgument(
            "pass_through", default_value="false",
            description="Run injector_node in --pass_through mode"),
        DeclareLaunchArgument(
            "autostart", default_value="true",
            description="Configure and activate injector_node automatically"),
        DeclareLaunchArgument(
            "configure_timeout", default_value="120.0",
            description="Seconds to keep retrying configure while the "
                        "source topics' publishers start"),
        DeclareLaunchArgument(
            "activate_delay", default_value="0.0",
            description="Seconds to wait between configure and activate"),
    ]


def scenario_file(context):
    """Absolute path of the `scenario` launch argument; it must exist."""
    path = os.path.abspath(os.path.expanduser(
        LaunchConfiguration("scenario").perform(context)))
    if not os.path.isfile(path):
        raise RuntimeError(f"Scenario file not found: {path}")
    return path


def scenario_injections(path):
    """(topic, source) for every injection in the scenario file."""
    with open(path) as f:
        scenario = yaml.safe_load(f) or {}
    return [(injection["topic"],
             injection.get("source") or f"{injection['topic']}_raw")
            for injection in scenario.get("injections") or []]


def is_true(value):
    return value.strip().lower() in ("true", "1", "yes")


def injector_actions(context, scenario_path, log_prefix):
    """injector_node plus the event handlers that configure and activate it.

    on_configure fails while a source topic has no publisher yet, so configure
    is retried until `configure_timeout`; activate follows `activate_delay`
    seconds after a successful configure.
    """
    args = [scenario_path]
    if is_true(LaunchConfiguration("pass_through").perform(context)):
        args.append("--pass_through")
    injector = LifecycleNode(
        package="faultjector",
        executable="injector_node",
        name="injector_node",
        namespace="",
        arguments=args,
        output="screen",
    )

    def change_state(transition_id):
        return EmitEvent(event=ChangeState(
            lifecycle_node_matcher=matches_action(injector),
            transition_id=transition_id))

    deadline = time.monotonic() + float(
        LaunchConfiguration("configure_timeout").perform(context))

    def retry_configure(context):
        if time.monotonic() > deadline:
            return [LogInfo(msg=f"[{log_prefix}] injector_node failed to "
                            "configure before configure_timeout, giving up")]
        return [LogInfo(msg=f"[{log_prefix}] injector_node configure failed, "
                        f"retrying in {CONFIGURE_RETRY_PERIOD}s"),
                TimerAction(period=CONFIGURE_RETRY_PERIOD,
                            actions=[change_state(
                                Transition.TRANSITION_CONFIGURE)])]

    autostart = IfCondition(LaunchConfiguration("autostart"))
    return [
        LogInfo(msg=f"[{log_prefix}] scenario: {scenario_path}"),
        injector,
        RegisterEventHandler(condition=autostart, event_handler=OnProcessStart(
            target_action=injector,
            on_start=[change_state(Transition.TRANSITION_CONFIGURE)])),
        RegisterEventHandler(condition=autostart,
                             event_handler=OnStateTransition(
                                 target_lifecycle_node=injector,
                                 start_state="configuring",
                                 goal_state="unconfigured",
                                 entities=[OpaqueFunction(
                                     function=retry_configure)])),
        RegisterEventHandler(condition=autostart,
                             event_handler=OnStateTransition(
                                 target_lifecycle_node=injector,
                                 start_state="configuring",
                                 goal_state="inactive",
                                 entities=[TimerAction(
                                     period=LaunchConfiguration(
                                         "activate_delay"),
                                     actions=[change_state(
                                         Transition.TRANSITION_ACTIVATE)])])),
    ]
