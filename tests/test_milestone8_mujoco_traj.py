"""Milestone 8 tests: MuJoCo Panda model, FK alignment, trajectory limits, and execution."""

import sys
from pathlib import Path
import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "build"))
import ik_core_cpp as ik  # noqa: E402
from sim.mujoco_sim import PandaMuJoCoSim  # noqa: E402
from sim.trajectory import PANDA_QDD_MAX, PANDA_QD_MAX, plan_joint_trajectory  # noqa: E402


def test_mujoco_fk_matches_cpp_ik_core():
    sim = PandaMuJoCoSim()
    m = ik.default_panda_model()
    rng = np.random.default_rng(77)

    for _ in range(25):
        q = rng.uniform(m.q_min, m.q_max)
        sim.reset(q)
        T_mj_flange = sim.get_ee_matrix(use_tcp=False)
        T_mj_tcp = sim.get_ee_matrix(use_tcp=True)

        fk = ik.panda_fk(q, m)
        assert np.allclose(T_mj_flange, fk.T_flange, atol=1e-6)
        assert np.allclose(T_mj_tcp, fk.T_tcp, atol=1e-6)


def test_cubic_and_quintic_trajectory_limits():
    m = ik.default_panda_model()
    q_start = m.q_home
    q_goal = m.q_home + np.array([1.5, -0.8, 1.2, 0.9, -1.4, 1.1, -1.3])

    for profile in ("cubic", "quintic"):
        traj = plan_joint_trajectory(q_start, q_goal, profile=profile)
        ts = np.linspace(0.0, traj.duration, 500)
        qs = []
        qds = []
        qdds = []
        for t in ts:
            q, qd, qdd = traj.sample(float(t))
            qs.append(q)
            qds.append(qd)
            qdds.append(qdd)

        qs = np.array(qs)
        qds = np.array(qds)
        qdds = np.array(qdds)

        assert np.allclose(qs[0], q_start, atol=1e-9)
        assert np.allclose(qs[-1], q_goal, atol=1e-9)
        assert np.allclose(qds[0], 0.0, atol=1e-9)
        assert np.allclose(qds[-1], 0.0, atol=1e-9)
        assert np.all(np.abs(qds) <= PANDA_QD_MAX + 1e-6)
        assert np.all(np.abs(qdds) <= PANDA_QDD_MAX + 1e-6)


def test_mujoco_trajectory_execution_reaches_ik_target():
    sim = PandaMuJoCoSim()
    m = ik.default_panda_model()
    solver = ik.create_solver("levenberg_marquardt", m)

    q_target_ref = m.q_home + np.array([0.35, 0.20, -0.25, 0.30, -0.20, 0.25, 0.30])
    T_target = ik.panda_fk_pose(q_target_ref, m, use_tcp=True)

    opts = ik.IKOptions()
    opts.use_tcp = True
    res = solver.solve(T_target, sim.get_joint_positions(), opts)
    assert res.success

    sim.command_trajectory(res.q, profile="quintic")
    sim.run_until_settled(extra_time=0.4)

    T_achieved = sim.get_ee_matrix(use_tcp=True)
    err = ik.pose_error_6d(T_achieved, T_target)
    assert np.linalg.norm(err[:3]) < 5e-3, f"MuJoCo position tracking error: {np.linalg.norm(err[:3])}"
    assert np.linalg.norm(err[3:]) < 1e-2, f"MuJoCo orientation tracking error: {np.linalg.norm(err[3:])}"
