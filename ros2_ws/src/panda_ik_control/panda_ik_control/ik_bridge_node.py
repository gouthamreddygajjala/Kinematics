"""ROS 2 bridge node communicating with the standalone C++ ZeroMQ IK worker."""

from __future__ import annotations

import json
import threading
import time
from typing import Any

import rclpy
import zmq
from geometry_msgs.msg import PoseStamped
from rclpy.node import Node
from sensor_msgs.msg import JointState
from std_msgs.msg import String

DEFAULT_Q_HOME = [0.0, -0.785398, 0.0, -2.356194, 0.0, 1.570796, 0.785398]


class IKBridgeNode(Node):
    """Bridges ROS 2 topics to the standalone C++ ZeroMQ IK worker."""

    def __init__(self) -> None:
        super().__init__("ik_bridge_node")
        self.declare_parameter("zmq_endpoint", "tcp://127.0.0.1:5555")
        self.declare_parameter("default_solver", "levenberg_marquardt")
        self.declare_parameter("zmq_timeout_ms", 5000)

        self._endpoint = self.get_parameter("zmq_endpoint").get_parameter_value().string_value
        self._selected_solver = (
            self.get_parameter("default_solver").get_parameter_value().string_value
        )
        self._timeout_ms = self.get_parameter("zmq_timeout_ms").get_parameter_value().integer_value

        self._q_current: list[float] = list(DEFAULT_Q_HOME)
        self._last_target_pose: dict[str, Any] | None = None
        self._zmq_lock = threading.Lock()

        self._zmq_ctx = zmq.Context()
        self._zmq_sock = self._create_zmq_socket()

        # Publishers
        self._ik_result_pub = self.create_publisher(String, "/panda/ik_result", 10)
        self._bench_result_pub = self.create_publisher(String, "/panda/benchmark_result", 10)
        self._traj_cmd_pub = self.create_publisher(String, "/panda/joint_trajectory_cmd", 10)
        self._target_pose_pub = self.create_publisher(PoseStamped, "/panda/target_pose", 10)

        # Subscribers
        self.create_subscription(JointState, "/joint_states", self._on_joint_states, 10)
        self.create_subscription(String, "/panda/solver_select", self._on_solver_select, 10)
        self.create_subscription(PoseStamped, "/panda/target_pose", self._on_target_pose, 10)
        self.create_subscription(String, "/panda/ik_request", self._on_ik_request, 10)
        self.create_subscription(String, "/panda/benchmark_request", self._on_benchmark_request, 10)

        self.get_logger().info(
            f"ik_bridge_node connected to ZMQ IK worker at {self._endpoint}"
        )

    def _create_zmq_socket(self) -> zmq.Socket:
        sock = self._zmq_ctx.socket(zmq.REQ)
        sock.setsockopt(zmq.RCVTIMEO, int(self._timeout_ms))
        sock.setsockopt(zmq.SNDTIMEO, int(self._timeout_ms))
        sock.setsockopt(zmq.LINGER, 0)
        sock.connect(self._endpoint)
        return sock

    def _call_worker(self, payload: dict[str, Any]) -> tuple[dict[str, Any], float]:
        """Send JSON request to standalone C++ IK worker and measure IPC roundtrip."""
        with self._zmq_lock:
            t0 = time.perf_counter()
            try:
                self._zmq_sock.send_json(payload)
                reply = self._zmq_sock.recv_json()
            except zmq.ZMQError as exc:
                # Recreate REQ socket to recover from ZMQ state machine error after timeout
                self._zmq_sock.close()
                self._zmq_sock = self._create_zmq_socket()
                raise RuntimeError(f"ZeroMQ IPC error: {exc}") from exc
            ipc_ms = (time.perf_counter() - t0) * 1000.0
            return reply, ipc_ms

    def _on_joint_states(self, msg: JointState) -> None:
        if len(msg.position) >= 7:
            self._q_current = [float(x) for x in msg.position[:7]]

    def _on_solver_select(self, msg: String) -> None:
        solver = msg.data.strip()
        if solver:
            self._selected_solver = solver
            self.get_logger().info(f"Selected IK solver: {self._selected_solver}")

    def _on_target_pose(self, msg: PoseStamped) -> None:
        p = msg.pose.position
        q = msg.pose.orientation
        self._last_target_pose = {
            "position": [float(p.x), float(p.y), float(p.z)],
            "quat_xyzw": [float(q.x), float(q.y), float(q.z), float(q.w)],
        }

    def _on_ik_request(self, msg: String) -> None:
        try:
            req = json.loads(msg.data)
        except Exception as exc:
            self.get_logger().error(f"Invalid ik_request JSON: {exc}")
            return

        solver = req.get("solver", self._selected_solver)
        self._selected_solver = solver
        use_tcp = bool(req.get("use_tcp", True))
        execute = bool(req.get("execute", False))
        profile = str(req.get("profile", "quintic"))

        if "target_pos" in req:
            target: dict[str, Any] = {"position": req["target_pos"]}
            if "target_quat_xyzw" in req:
                target["quat_xyzw"] = req["target_quat_xyzw"]
            elif "target_rpy" in req:
                target["rpy"] = req["target_rpy"]
            else:
                target["quat_xyzw"] = [0.0, 0.0, 0.0, 1.0]
        elif self._last_target_pose is not None:
            target = self._last_target_pose
        else:
            self._publish_error(solver, "no_target_pose_provided")
            return

        # Publish PoseStamped so MuJoCo updates target frame marker
        if "quat_xyzw" in target:
            ps = PoseStamped()
            ps.header.stamp = self.get_clock().now().to_msg()
            ps.header.frame_id = "panda_link0"
            ps.pose.position.x = float(target["position"][0])
            ps.pose.position.y = float(target["position"][1])
            ps.pose.position.z = float(target["position"][2])
            ps.pose.orientation.x = float(target["quat_xyzw"][0])
            ps.pose.orientation.y = float(target["quat_xyzw"][1])
            ps.pose.orientation.z = float(target["quat_xyzw"][2])
            ps.pose.orientation.w = float(target["quat_xyzw"][3])
            self._target_pose_pub.publish(ps)

        worker_req = {
            "cmd": "solve",
            "solver": solver,
            "target": target,
            "q_init": req.get("q_init", self._q_current),
            "use_tcp": use_tcp,
            "max_iterations": int(req.get("max_iterations", 200)),
            "q7_redundant": float(req.get("q7_redundant", self._q_current[6])),
        }

        try:
            reply, ipc_ms = self._call_worker(worker_req)
        except Exception as exc:
            self._publish_error(solver, str(exc))
            return

        reply["ipc_roundtrip_ms"] = ipc_ms
        reply["target"] = target

        out_msg = String()
        out_msg.data = json.dumps(reply)
        self._ik_result_pub.publish(out_msg)

        # Never execute a failed or invalid IK result
        if execute and reply.get("ok") and reply.get("success") and reply.get("within_limits"):
            traj_msg = String()
            traj_msg.data = json.dumps({
                "q_goal": reply["q"],
                "profile": profile,
                "duration": req.get("duration", None),
            })
            self._traj_cmd_pub.publish(traj_msg)

    def _on_benchmark_request(self, msg: String) -> None:
        try:
            req = json.loads(msg.data) if msg.data.strip() else {}
        except Exception as exc:
            self.get_logger().error(f"Invalid benchmark_request JSON: {exc}")
            return

        worker_req = {
            "cmd": "benchmark",
            "num_tasks": int(req.get("num_tasks", 30)),
            "seed": int(req.get("seed", 42)),
            "use_tcp": bool(req.get("use_tcp", True)),
            "solvers": req.get("solvers", []),
        }
        try:
            reply, ipc_ms = self._call_worker(worker_req)
            reply["ipc_roundtrip_ms"] = ipc_ms
            out_msg = String()
            out_msg.data = json.dumps(reply)
            self._bench_result_pub.publish(out_msg)
        except Exception as exc:
            err_msg = String()
            err_msg.data = json.dumps({"ok": False, "error": str(exc)})
            self._bench_result_pub.publish(err_msg)

    def _publish_error(self, solver: str, message: str) -> None:
        msg = String()
        msg.data = json.dumps({
            "ok": False,
            "success": False,
            "solver_name": solver,
            "message": message,
        })
        self._ik_result_pub.publish(msg)

    def destroy_node(self) -> bool:
        try:
            self._zmq_sock.close()
            self._zmq_ctx.term()
        except Exception:
            pass
        return super().destroy_node()


def main(args: list[str] | None = None) -> None:
    rclpy.init(args=args)
    node = IKBridgeNode()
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
