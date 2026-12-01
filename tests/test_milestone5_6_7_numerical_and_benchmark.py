"""Milestone 5, 6, 7 tests: All 7 numerical IK solvers, factory, and benchmarking."""

import sys
from pathlib import Path
import numpy as np
import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "build"))
import ik_core_cpp as ik  # noqa: E402


def test_solver_factory_registry():
    names = ik.available_solvers()
    expected = {
        "analytical_panda",
        "jacobian_transpose",
        "pseudoinverse",
        "dls",
        "adaptive_dls",
        "newton_raphson",
        "levenberg_marquardt",
        "null_space",
    }
    assert set(names) == expected
    with pytest.raises(Exception):
        ik.create_solver("nonexistent_solver")


@pytest.mark.parametrize(
    "solver_name",
    [
        "analytical_panda",
        "jacobian_transpose",
        "pseudoinverse",
        "dls",
        "adaptive_dls",
        "newton_raphson",
        "levenberg_marquardt",
        "null_space",
    ],
)
def test_all_solvers_converge_on_reachable_target(solver_name):
    m = ik.default_panda_model()
    solver = ik.create_solver(solver_name, m)
    assert solver.name() == solver_name

    # Perturbed target from q_home
    q_goal = m.q_home + np.array([0.25, -0.15, 0.20, 0.25, -0.20, 0.20, -0.25])
    T_target = ik.panda_fk_pose(q_goal, m, use_tcp=True)

    opts = ik.IKOptions()
    opts.use_tcp = True
    opts.max_iterations = 500 if solver_name == "jacobian_transpose" else 200

    res = solver.solve(T_target, m.q_home, opts)
    assert res.success, f"{solver_name} failed: {res.message}, pos_err={res.pos_error}"
    assert res.within_limits
    assert res.pos_error <= opts.pos_tol
    assert res.rot_error <= opts.rot_tol
    assert res.computation_time_ms >= 0.0
    assert res.manipulability > 0.0

    # Unreachable target must fail gracefully
    T_far = ik.make_transform(np.eye(3), [3.0, 0.0, 0.5])
    res_fail = solver.solve(T_far, m.q_home, opts)
    assert not res_fail.success


def test_benchmark_harness_all_solvers():
    m = ik.default_panda_model()
    tasks = ik.generate_panda_benchmark_tasks(30, seed=42, model=m, use_tcp=False)
    assert len(tasks) == 30

    opts = ik.IKOptions()
    opts.max_iterations = 250
    stats_list = ik.run_ik_benchmark(tasks, [], opts, m)
    assert len(stats_list) == 8

    for st in stats_list:
        assert st.num_trials == 30
        assert 0.0 <= st.success_rate <= 1.0
        assert st.mean_time_ms >= 0.0
        assert st.median_time_ms >= 0.0
        assert st.p95_time_ms >= st.median_time_ms
        assert st.joint_limit_violations == 0
        # Analytical & LM/NR/DLS should have high success rate on reachable tasks
        if st.solver_name in ("analytical_panda", "levenberg_marquardt", "adaptive_dls"):
            assert st.success_rate >= 0.8, f"{st.solver_name} success_rate={st.success_rate}"
