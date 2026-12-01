"""ROS 2 node owning the Franka Panda MuJoCo simulation and trajectory execution."""

from __future__ import annotations

import json
import os
import sys
from pathlib import Path
from typing import Any

import numpy as np
import rclpy
from geometry_msgs.msg import PoseStamped
from rclpy.node import Node
from sensor_msgs.msg import JointState
from std_msgs.msg import Empty, String

# Locate project root so `sim` package can be imported regardless of colcon install dir
_DEFAULT_ROOT = Path(__file__).resolve().parents[4]
_PROJECT_ROOT = Path(os.environ.get("PANDA_IK_PROJECT_ROOT", str(_DEFAULT_ROOT)))
if not (_PROJECT_ROOT / "sim").exists():
    # Fallback to cwd if launched from project root
    if (Path.cwd() / "sim").exists():
        _PROJECT_ROOT = Path.cwd()
if str(_PROJECT_ROOT) not in sys.path:
    sys.path.insert(0, str(_PROJECT_ROOT))

from sim.mujoco_sim import PandaMuJoCoSim  # noqa: E402
from sim.trajectory import PANDA_Q_HOME  # noqa: E402

JOINT_NAMES = [
    "panda_joint1",
    "panda_joint2",
    "panda_joint3",
    "panda_joint4",
    "panda_joint5",
    "panda_joint6",
    "panda_joint7",
]


class MuJoCoSimNode(Node):
    """ROS 2 Humble node managing the MuJoCo Panda simulation."""

    def __init__(self) -> None:
        super().__init__("mujoco_sim_node")
        self.declare_parameter("use_viewer", False)
        self.declare_parameter("publish_rate_hz", 50.0)
        self.declare_parameter("model_path", str(_PROJECT_ROOT / "sim" / "models" / "panda.xml"))

        model_path = self.get_parameter("model_path").get_parameter_value().string_value
        use_viewer = self.get_parameter("use_viewer").get_parameter_value().bool_value
        rate_hz = self.get_parameter("publish_rate_hz").get_parameter_value().double_value

        self.sim = PandaMuJoCoSim(model_path=model_path)
        self._viewer: Any = None
        if use_viewer:
            try:
                import mujoco.viewer
                self._viewer = mujoco.viewer.launch_passive(self.sim.model, self.sim.data)
                self.get_logger().info("Launched MuJoCo interactive passive viewer.")
            except Exception as exc:
                self.get_logger().warn(f"Could not launch MuJoCo viewer (running headless): {exc}")

        # Publishers
        self._joint_pub = self.create_publisher(JointState, "/joint_states", 10)
        self._tcp_pose_pub = self.create_publisher(PoseStamped, "/panda/ee_pose", 10)
        self._flange_pose_pub = self.create_publisher(PoseStamped, "/panda/flange_pose", 10)
        self._status_pub = self.create_publisher(String, "/panda/sim_status", 10)

        # Subscribers
        self.create_subscription(String, "/panda/joint_trajectory_cmd", self._on_traj_cmd, 10)
        self.create_subscription(JointState, "/panda/joint_command", self._on_joint_cmd, 10)
        self.create_subscription(Empty, "/panda/reset_cmd", self._on_reset_empty, 10)
        self.create_subscription(String, "/panda/reset_robot", self._on_reset_json, 10)
        self.create_subscription(PoseStamped, "/panda/target_pose", self._on_target_pose, 10)

        self._steps_per_tick = max(1, int(round((1.0 / rate_hz) / self.sim.dt)))
        self._timer = self.create_timer(1.0 / rate_hz, self._on_timer)
        self.get_logger().info(
            f"mujoco_sim_node started (dt={self.sim.dt}s, steps/tick={self._steps_per_tick})"
        )

    def _on_traj_cmd(self, msg: String) -> None:
        try:
            data = json.loads(msg.data)
            q_goal = np.asarray(data["q_goal"], dtype=np.float64)
            profile = data.get("profile", "quintic")
            duration = data.get("duration", None)
            traj = self.sim.command_trajectory(q_goal, profile=profile, duration=duration)
            self.get_logger().info(
                f"Executing {traj.profile} trajectory (duration={traj.duration:.2f}s)"
            )
        except Exception as exc:
            self.get_logger().error(f"Invalid trajectory command: {exc}")

    def _on_joint_cmd(self, msg: JointState) -> None:
        if len(msg.position) >= 7:
            try:
                self.sim.command_trajectory(msg.position[:7], profile="quintic")
            except Exception as exc:
                self.get_logger().error(f"Invalid joint_command: {exc}")

    def _on_reset_empty(self, _msg: Empty) -> None:
        self.sim.reset(PANDA_Q_HOME)
        self.get_logger().info("Reset MuJoCo Panda to home configuration.")

    def _on_reset_json(self, _msg: String) -> None:
        self.sim.reset(PANDA_Q_HOME)
        self.get_logger().info("Reset MuJoCo Panda to home configuration.")

    def _on_target_pose(self, msg: PoseStamped) -> None:
        p = msg.pose.position
        q = msg.pose.orientation
        self.sim.set_target_pose_marker([p.x, p.y, p.z], [q.x, q.y, q.z, q.w])

    def _on_timer(self) -> None:
        self.sim.step(self._steps_per_tick)
        if self._viewer is not None:
            try:
                self._viewer.sync()
            except Exception:
                self._viewer = None

        now = self.get_clock().now().to_msg()
        q = self.sim.get_joint_positions()
        qd = self.sim.get_joint_velocities()

        js = JointState()
        js.header.stamp = now
        js.header.frame_id = "panda_link0"
        js.name = JOINT_NAMES
        js.position = q.tolist()
        js.velocity = qd.tolist()
        self._joint_pub.publish(js)

        tcp_pos, tcp_quat = self.sim.get_tcp_pose()
        tcp_msg = PoseStamped()
        tcp_msg.header.stamp = now
        tcp_msg.header.frame_id = "panda_link0"
        tcp_msg.pose.position.x = float(tcp_pos[0])
        tcp_msg.pose.position.y = float(tcp_pos[1])
        tcp_msg.pose.position.z = float(tcp_pos[2])
        tcp_msg.pose.orientation.x = float(tcp_quat[0])
        tcp_msg.pose.orientation.y = float(tcp_quat[1])
        tcp_msg.pose.orientation.z = float(tcp_quat[2])
        tcp_msg.pose.orientation.w = float(tcp_quat[3])
        self._tcp_pose_pub.publish(tcp_msg)

        fl_pos, fl_quat = self.sim.get_flange_pose()
        fl_msg = PoseStamped()
        fl_msg.header.stamp = now
        fl_msg.header.frame_id = "panda_link0"
        fl_msg.pose.position.x = float(fl_pos[0])
        fl_msg.pose.position.y = float(fl_pos[1])
        fl_msg.pose.position.z = float(fl_pos[2])
        fl_msg.pose.orientation.x = float(fl_quat[0])
        fl_msg.pose.orientation.y = float(fl_quat[1])
        fl_msg.pose.orientation.z = float(fl_quat[2])
        fl_msg.pose.orientation.w = float(fl_quat[3])
        self._flange_pose_pub.publish(fl_msg)

        status = {
            "is_executing": self.sim.is_executing,
            "q": q.tolist(),
            "qd": qd.tolist(),
            "ee_pos": tcp_pos.tolist(),
            "ee_quat_xyzw": tcp_quat.tolist(),
            "flange_pos": fl_pos.tolist(),
            "flange_quat_xyzw": fl_quat.tolist(),
        }
        status_msg = String()
        status_msg.data = json.dumps(status)
        self._status_pub.publish(status_msg)


def main(args: list[str] | None = None) -> None:
    rclpy.init(args=args)
    node = MuJoCoSimNode()
    try:
        rclpy.spin(node)
    except KeyboardInterrupt:
        pass
    finally:
        node.destroy_node()
        if rclpy.ok():
            rclpy.shutdown()


if __name__ == "__main__":
    main()
