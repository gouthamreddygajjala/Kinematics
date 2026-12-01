"""Milestone 1 & 2 tests: C++ Panda model, transforms, and forward kinematics."""

import sys
from pathlib import Path
import numpy as np
from scipy.spatial.transform import Rotation

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "build"))
import ik_core_cpp as ik  # noqa: E402


def test_panda_model_dimensions_and_limits():
    m = ik.default_panda_model()
    assert m.num_joints == 7
    assert len(m.mdh_params) == 7
    assert np.all(m.q_min < m.q_max)
    assert m.within_joint_limits(m.q_home)
    assert m.within_joint_limits(m.q_mid())
    assert np.allclose(m.joint_limit_violation(m.q_home), 0.0)

    q_bad = m.q_max.copy()
    q_bad[3] += 0.2
    assert not m.within_joint_limits(q_bad)
    assert np.isclose(m.joint_limit_violation(q_bad)[3], 0.2)
    assert m.within_joint_limits(m.clamp_joints(q_bad))


def test_rpy_quat_and_pose_error():
    rng = np.random.default_rng(42)
    for _ in range(50):
        rpy = rng.uniform([-np.pi, -0.45 * np.pi, -np.pi], [np.pi, 0.45 * np.pi, np.pi])
        R = ik.rpy_to_matrix(*rpy)
        R_scipy = Rotation.from_euler("xyz", rpy, degrees=False).as_matrix()
        assert np.allclose(R, R_scipy, atol=1e-12)

        rpy_rec = ik.matrix_to_rpy(R)
        assert np.allclose(ik.rpy_to_matrix(*rpy_rec), R, atol=1e-11)

        q = ik.matrix_to_quat(R)
        assert np.isclose(np.linalg.norm(q), 1.0)
        assert q[3] >= 0.0
        assert np.allclose(ik.quat_to_matrix(q), R, atol=1e-12)

    R1 = ik.rpy_to_matrix(0.2, -0.4, 0.7)
    R2 = ik.rpy_to_matrix(-0.3, 0.5, -1.1)
    T1 = ik.make_transform(R1, [0.3, -0.2, 0.5])
    T2 = ik.make_transform(R2, [0.45, 0.1, 0.35])
    assert ik.is_valid_transform(T1)
    assert np.allclose(T1 @ ik.invert_transform(T1), np.eye(4), atol=1e-12)

    err = ik.pose_error_6d(T1, T2)
    assert np.allclose(err[:3], T2[:3, 3] - T1[:3, 3], atol=1e-12)
    R_reconstructed = Rotation.from_rotvec(err[3:]).as_matrix() @ R1
    assert np.allclose(R_reconstructed, R2, atol=1e-11)


def test_panda_fk_matches_urdf_reference():
    m = ik.default_panda_model()
    rng = np.random.default_rng(123)
    for _ in range(100):
        q = rng.uniform(m.q_min, m.q_max)
        fk = ik.panda_fk(q)
        T_ref = ik.panda_urdf_fk_reference(q)
        assert ik.is_valid_transform(fk.T_flange)
        assert ik.is_valid_transform(fk.T_tcp)
        assert np.allclose(fk.T_flange, T_ref, atol=1e-12)


def test_panda_zero_home_and_tcp():
    m = ik.default_panda_model()
    fk_zero = ik.panda_fk(np.zeros(7))
    expected_pos = np.array([0.088, 0.0, 0.333 + 0.316 + 0.384 - 0.107])
    assert np.allclose(fk_zero.T_flange[:3, 3], expected_pos, atol=1e-12)

    fk_flange = ik.panda_fk(m.q_home, use_tcp=False)
    fk_tcp = ik.panda_fk(m.q_home, use_tcp=True)
    assert np.allclose(fk_flange.T_ee, fk_flange.T_flange)
    assert np.allclose(fk_tcp.T_ee, fk_tcp.T_tcp)
    assert np.allclose(fk_tcp.T_tcp, fk_flange.T_flange @ m.T_tcp_from_flange(), atol=1e-12)


def test_generic_standard_and_modified_dh_planar_2r():
    l1, l2 = 0.5, 0.3
    std_dh = [ik.DHRow(l1, 0.0, 0.0, 0.0), ik.DHRow(l2, 0.0, 0.0, 0.0)]
    mdh = [ik.DHRow(0.0, 0.0, 0.0, 0.0), ik.DHRow(l1, 0.0, 0.0, 0.0)]
    T_tool = ik.make_transform(np.eye(3), [l2, 0.0, 0.0])

    q = [0.4, -0.7]
    T_std = ik.forward_kinematics_standard_dh(std_dh, q)[-1]
    T_mdh = ik.forward_kinematics_modified_dh(mdh, q, T_tool=T_tool)[-1]

    x_exp = l1 * np.cos(q[0]) + l2 * np.cos(q[0] + q[1])
    y_exp = l1 * np.sin(q[0]) + l2 * np.sin(q[0] + q[1])
    assert np.allclose(T_std[:3, 3], [x_exp, y_exp, 0.0], atol=1e-12)
    assert np.allclose(T_mdh[:3, 3], [x_exp, y_exp, 0.0], atol=1e-12)
