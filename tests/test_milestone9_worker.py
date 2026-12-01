"""Milestone 9 tests: Standalone C++ ZeroMQ IK worker process."""

import json
import subprocess
import sys
import time
from pathlib import Path
import numpy as np
import zmq

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "build"))
import ik_core_cpp as ik  # noqa: E402


def test_cpp_ik_worker_zmq_ping_solve_benchmark():
    worker_bin = ROOT / "build" / "ik_worker"
    assert worker_bin.exists(), "ik_worker binary not built"

    endpoint = "tcp://127.0.0.1:5591"
    proc = subprocess.Popen(
        [str(worker_bin), "--endpoint", endpoint],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    )
    ctx = zmq.Context()
    sock = ctx.socket(zmq.REQ)
    sock.setsockopt(zmq.RCVTIMEO, 5000)
    sock.setsockopt(zmq.LINGER, 0)

    try:
        sock.connect(endpoint)
        time.sleep(0.2)

        # 1. Ping
        sock.send_json({"cmd": "ping"})
        pong = sock.recv_json()
        assert pong["ok"] is True
        assert set(pong["solvers"]) == set(ik.available_solvers())

        # 2. Solve
        m = ik.default_panda_model()
        q_goal = m.q_home + np.array([0.2, -0.1, 0.15, 0.2, -0.15, 0.15, -0.2])
        T_target = ik.panda_fk_pose(q_goal, m, use_tcp=True)
        pos = T_target[:3, 3].tolist()
        quat = ik.matrix_to_quat(T_target[:3, :3]).tolist()

        sock.send_json({
            "cmd": "solve",
            "solver": "levenberg_marquardt",
            "target": {"position": pos, "quat_xyzw": quat},
            "q_init": m.q_home.tolist(),
            "use_tcp": True,
        })
        res = sock.recv_json()
        assert res["ok"] is True
        assert res["success"] is True
        assert res["within_limits"] is True
        assert res["pos_error"] < 1e-4
        assert res["rot_error"] < 1e-3
        assert res["computation_time_ms"] >= 0.0

        # 3. Benchmark
        sock.send_json({"cmd": "benchmark", "num_tasks": 10, "seed": 7, "use_tcp": True})
        bench = sock.recv_json()
        assert bench["ok"] is True
        assert bench["num_tasks"] == 10
        assert len(bench["results"]) == 8
    finally:
        sock.close()
        ctx.term()
        proc.terminate()
        proc.wait(timeout=5)
