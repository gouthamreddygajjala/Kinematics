"""Milestone 10/12 E2E test: C++ ik_worker + ROS 2 nodes + MuJoCo + WebSocket bridge."""

import asyncio
import json
import os
import signal
import subprocess
import sys
import time
from pathlib import Path

import numpy as np
import websockets

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "build"))
import ik_core_cpp as ik  # noqa: E402


async def _run_ws_e2e(ws_url: str) -> None:
    m = ik.default_panda_model()
    q_goal = m.q_home + np.array([0.25, -0.15, 0.20, 0.20, -0.15, 0.20, -0.20])
    T_target = ik.panda_fk_pose(q_goal, m, use_tcp=True)
    target_pos = T_target[:3, 3].tolist()
    target_quat = ik.matrix_to_quat(T_target[:3, :3]).tolist()

    # Wait for rosbridge_ws_node to accept connections
    ws = None
    for _ in range(30):
        try:
            ws = await websockets.connect(ws_url)
            break
        except Exception:
            await asyncio.sleep(0.25)
    assert ws is not None, "Could not connect to WebSocket bridge"

    try:
        for topic, mtype in [
            ("/joint_states", "sensor_msgs/JointState"),
            ("/panda/ee_pose", "geometry_msgs/PoseStamped"),
            ("/panda/ik_result", "std_msgs/String"),
            ("/panda/benchmark_result", "std_msgs/String"),
        ]:
            await ws.send(json.dumps({"op": "subscribe", "topic": topic, "type": mtype}))

        await asyncio.sleep(0.4)

        # Publish IK request with execute=True
        await ws.send(json.dumps({
            "op": "publish",
            "topic": "/panda/ik_request",
            "type": "std_msgs/String",
            "msg": {
                "data": json.dumps({
                    "solver": "levenberg_marquardt",
                    "target_pos": target_pos,
                    "target_quat_xyzw": target_quat,
                    "use_tcp": True,
                    "execute": True,
                    "profile": "quintic",
                })
            },
        }))

        ik_res = None
        ee_reached = False
        deadline = time.monotonic() + 12.0
        while time.monotonic() < deadline and (ik_res is None or not ee_reached):
            raw = await asyncio.wait_for(ws.recv(), timeout=5.0)
            pkt = json.loads(raw)
            topic = pkt.get("topic")
            if topic == "/panda/ik_result":
                ik_res = json.loads(pkt["msg"]["data"])
                assert ik_res["success"] is True
                assert ik_res["within_limits"] is True
                assert ik_res["pos_error"] < 1e-4
            elif topic == "/panda/ee_pose" and ik_res is not None:
                p = pkt["msg"]["pose"]["position"]
                dist = float(np.linalg.norm(np.array([p["x"], p["y"], p["z"]]) - np.array(target_pos)))
                if dist < 5e-3:
                    ee_reached = True

        assert ik_res is not None, "Did not receive /panda/ik_result"
        assert ee_reached, "MuJoCo Panda did not reach target TCP pose"

        # Publish benchmark request
        await ws.send(json.dumps({
            "op": "publish",
            "topic": "/panda/benchmark_request",
            "type": "std_msgs/String",
            "msg": {"data": json.dumps({"num_tasks": 10, "seed": 7, "use_tcp": True})},
        }))

        bench_res = None
        deadline = time.monotonic() + 10.0
        while time.monotonic() < deadline and bench_res is None:
            raw = await asyncio.wait_for(ws.recv(), timeout=5.0)
            pkt = json.loads(raw)
            if pkt.get("topic") == "/panda/benchmark_result":
                bench_res = json.loads(pkt["msg"]["data"])

        assert bench_res is not None and bench_res["ok"] is True
        assert len(bench_res["results"]) == 8
    finally:
        await ws.close()


def test_end_to_end_ros2_mujoco_worker_websocket():
    cmd = (
        "source /opt/ros/humble/setup.bash && "
        f"source {ROOT}/ros2_ws/install/setup.bash && "
        f"PANDA_IK_PROJECT_ROOT={ROOT} "
        "ros2 launch panda_ik_control panda_ik_system.launch.py "
        "ws_port:=9095 zmq_endpoint:=tcp://127.0.0.1:5595"
    )
    proc = subprocess.Popen(
        ["bash", "-lc", cmd],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        preexec_fn=os.setsid,
    )
    try:
        asyncio.run(_run_ws_e2e("ws://127.0.0.1:9095"))
    finally:
        os.killpg(os.getpgid(proc.pid), signal.SIGINT)
        try:
            proc.wait(timeout=6)
        except subprocess.TimeoutExpired:
            os.killpg(os.getpgid(proc.pid), signal.SIGKILL)
            proc.wait()
