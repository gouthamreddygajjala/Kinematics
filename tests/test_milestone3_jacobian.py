"""Milestone 3 tests: Analytical geometric Jacobian vs numerical finite-difference."""

import sys
from pathlib import Path
import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "build"))
import ik_core_cpp as ik  # noqa: E402


def test_analytical_jacobian_matches_numerical():
    m = ik.default_panda_model()
    rng = np.random.default_rng(7)
    for use_tcp in (False, True):
        for _ in range(30):
            q = rng.uniform(m.q_min, m.q_max)
            J_ana = ik.panda_jacobian(q, m, use_tcp=use_tcp)
            J_num = ik.panda_numerical_jacobian(q, m, use_tcp=use_tcp, eps=1e-7)
            assert J_ana.shape == (6, 7)
            assert np.allclose(J_ana, J_num, atol=1e-6)


def test_manipulability_and_singularities():
    m = ik.default_panda_model()
    J_home = ik.panda_jacobian(m.q_home)
    w_home = ik.yoshikawa_manipulability(J_home)
    cond_home = ik.jacobian_condition_number(J_home)
    s_min_home = ik.jacobian_min_singular_value(J_home)

    assert w_home > 0.01
    assert s_min_home > 0.05
    assert 1.0 <= cond_home < 50.0

    # At q = 0, Panda has aligned axes (elbow/shoulder singularity-like) -> lower manipulability
    J_zero = ik.panda_jacobian(np.zeros(7))
    w_zero = ik.yoshikawa_manipulability(J_zero)
    assert w_zero < w_home
