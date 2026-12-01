"""Milestone 4 tests: Generic 6-DOF spherical-wrist IK and Panda geometric analytical IK."""

import sys
from pathlib import Path
import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "build"))
import ik_core_cpp as ik  # noqa: E402


def test_spherical_wrist_6dof_analytical_ik():
    params = ik.SphericalWrist6DOFParams()
    rng = np.random.default_rng(101)
    for _ in range(50):
        q_gt = rng.uniform([-2.5, -1.2, -2.5, -2.5, -1.8, -2.5], [2.5, 1.2, 2.5, 2.5, 1.8, 2.5])
        if abs(q_gt[4]) < 0.1:
            q_gt[4] = 0.5
        T_target = ik.spherical_wrist_6dof_fk(q_gt, params)
        sols = ik.solve_spherical_wrist_6dof(T_target, params, filter_limits=True)
        assert len(sols) >= 1
        found_gt = False
        for q_sol in sols:
            T_rec = ik.spherical_wrist_6dof_fk(q_sol, params)
            err = ik.pose_error_6d(T_rec, T_target)
            assert np.linalg.norm(err[:3]) < 1e-6
            assert np.linalg.norm(err[3:]) < 1e-5
            if np.linalg.norm(q_sol - q_gt) < 1e-5:
                found_gt = True
        assert found_gt, "Ground-truth branch was not recovered!"

    # Unreachable target (10 m away)
    T_far = ik.make_transform(np.eye(3), [10.0, 0.0, 0.0])
    assert len(ik.solve_spherical_wrist_6dof(T_far, params)) == 0


def test_panda_analytical_ik_for_q7_random_poses():
    m = ik.default_panda_model()
    rng = np.random.default_rng(202)
    recovered_count = 0
    total = 100
    for _ in range(total):
        q_gt = rng.uniform(m.q_min + 0.05, m.q_max - 0.05)
        T_target = ik.panda_fk_pose(q_gt, m, use_tcp=False)
        sols = ik.panda_analytical_ik_for_q7(T_target, float(q_gt[6]), m, use_tcp=False, filter_limits=True)
        assert len(sols) >= 1
        for q_sol in sols:
            assert m.within_joint_limits(q_sol, 1e-5)
            err = ik.pose_error_6d(ik.panda_fk_pose(q_sol, m), T_target)
            assert np.linalg.norm(err[:3]) < 1e-4
            assert np.linalg.norm(err[3:]) < 1e-3
            if np.linalg.norm(q_sol - q_gt) < 1e-4:
                recovered_count += 1
                break
    assert recovered_count == total


def test_panda_analytical_solver_interface_and_tcp():
    m = ik.default_panda_model()
    solver = ik.PandaAnalyticalIK(m)
    assert solver.name() == "analytical_panda"

    # Reachable TCP target with q7 sweep
    q_gt = np.array([0.4, -0.5, -0.3, -2.1, 0.2, 1.8, 1.1])
    T_tcp = ik.panda_fk_pose(q_gt, m, use_tcp=True)
    opts = ik.IKOptions()
    opts.use_tcp = True
    opts.q7_redundant = -0.5  # Intentionally different from q_gt[6]
    opts.sweep_q7_if_needed = True

    res = solver.solve(T_tcp, m.q_home, opts)
    assert res.success
    assert res.within_limits
    assert res.pos_error < 1e-4
    assert res.rot_error < 1e-3
    assert res.computation_time_ms >= 0.0
    assert len(res.candidate_solutions) >= 1

    # Unreachable target
    T_far = ik.make_transform(np.eye(3), [3.0, 0.0, 0.5])
    res_fail = solver.solve(T_far, m.q_home, opts)
    assert not res_fail.success
    assert res_fail.message == "no_valid_analytical_branch"
