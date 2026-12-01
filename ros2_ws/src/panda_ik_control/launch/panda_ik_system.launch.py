"""Launch standalone C++ IK worker, MuJoCo sim node, IK bridge node, and WebSocket bridge."""

import os
from pathlib import Path

from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument, ExecuteProcess
from launch.conditions import IfCondition, UnlessCondition
from launch.substitutions import LaunchConfiguration
from launch_ros.actions import Node


def generate_launch_description() -> LaunchDescription:
    project_root = Path(
        os.environ.get("PANDA_IK_PROJECT_ROOT", str(Path(__file__).resolve().parents[4]))
    )
    worker_bin = str(project_root / "build" / "ik_worker")

    use_viewer_arg = DeclareLaunchArgument("use_viewer", default_value="false")
    use_rosbridge_suite_arg = DeclareLaunchArgument("use_rosbridge_suite", default_value="false")
    zmq_endpoint_arg = DeclareLaunchArgument("zmq_endpoint", default_value="tcp://127.0.0.1:5555")
    ws_port_arg = DeclareLaunchArgument("ws_port", default_value="9090")

    ik_worker_proc = ExecuteProcess(
        cmd=[worker_bin, "--endpoint", LaunchConfiguration("zmq_endpoint")],
        output="screen",
    )

    mujoco_node = Node(
        package="panda_ik_control",
        executable="mujoco_sim_node",
        name="mujoco_sim_node",
        output="screen",
        parameters=[
            {"use_viewer": LaunchConfiguration("use_viewer")},
            {"model_path": str(project_root / "sim" / "models" / "panda.xml")},
        ],
    )

    ik_bridge_node = Node(
        package="panda_ik_control",
        executable="ik_bridge_node",
        name="ik_bridge_node",
        output="screen",
        parameters=[
            {"zmq_endpoint": LaunchConfiguration("zmq_endpoint")},
        ],
    )

    rosbridge_fallback = Node(
        package="panda_ik_control",
        executable="rosbridge_ws_node",
        name="rosbridge_ws_node",
        output="screen",
        parameters=[{"port": LaunchConfiguration("ws_port")}],
        condition=UnlessCondition(LaunchConfiguration("use_rosbridge_suite")),
    )

    rosbridge_suite_node = Node(
        package="rosbridge_server",
        executable="rosbridge_websocket",
        name="rosbridge_websocket",
        output="screen",
        parameters=[{"port": LaunchConfiguration("ws_port")}],
        condition=IfCondition(LaunchConfiguration("use_rosbridge_suite")),
    )

    return LaunchDescription([
        use_viewer_arg,
        use_rosbridge_suite_arg,
        zmq_endpoint_arg,
        ws_port_arg,
        ik_worker_proc,
        mujoco_node,
        ik_bridge_node,
        rosbridge_fallback,
        rosbridge_suite_node,
    ])
