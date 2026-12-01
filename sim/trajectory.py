"""Smooth cubic and quintic joint-space trajectory generation with velocity & acceleration limits."""

from __future__ import annotations

from dataclasses import dataclass
from typing import Literal
import numpy as np
from numpy.typing import ArrayLike, NDArray

# Panda operational limits (rad, rad/s, rad/s^2)
PANDA_Q_MIN = np.array([-2.8973, -1.7628, -2.8973, -3.0718, -2.8973, -0.0175, -2.8973], dtype=np.float64)
PANDA_Q_MAX = np.array([2.8973, 1.7628, 2.8973, -0.0698, 2.8973, 3.7525, 2.8973], dtype=np.float64)
PANDA_QD_MAX = np.array([2.1750, 2.1750, 2.1750, 2.1750, 2.6100, 2.6100, 2.6100], dtype=np.float64)
PANDA_QDD_MAX = np.array([15.0, 7.5, 10.0, 12.5, 15.0, 20.0, 20.0], dtype=np.float64)
PANDA_Q_HOME = np.array([0.0, -0.785398, 0.0, -2.356194, 0.0, 1.570796, 0.785398], dtype=np.float64)


@dataclass
class JointTrajectory:
    """Time-parameterized smooth joint trajectory."""

    q_start: NDArray[np.float64]
    q_goal: NDArray[np.float64]
    duration: float
    profile: Literal["cubic", "quintic"] = "quintic"

    def sample(self, t: float) -> tuple[NDArray[np.float64], NDArray[np.float64], NDArray[np.float64]]:
        """Evaluate (q, qd, qdd) at time t in [0, duration]."""
        if self.duration <= 0.0 or t >= self.duration:
            return self.q_goal.copy(), np.zeros_like(self.q_goal), np.zeros_like(self.q_goal)
        if t <= 0.0:
            return self.q_start.copy(), np.zeros_like(self.q_start), np.zeros_like(self.q_start)

        T = self.duration
        s = t / T
        dq = self.q_goal - self.q_start

        if self.profile == "cubic":
            # p(s) = 3 s^2 - 2 s^3
            p = 3.0 * s * s - 2.0 * s * s * s
            dp_ds = 6.0 * s - 6.0 * s * s
            d2p_ds2 = 6.0 - 12.0 * s
        elif self.profile == "quintic":
            # p(s) = 10 s^3 - 15 s^4 + 6 s^5
            s2 = s * s
            s3 = s2 * s
            s4 = s3 * s
            s5 = s4 * s
            p = 10.0 * s3 - 15.0 * s4 + 6.0 * s5
            dp_ds = 30.0 * s2 - 60.0 * s3 + 30.0 * s4
            d2p_ds2 = 60.0 * s - 180.0 * s2 + 120.0 * s3
        else:
            raise ValueError(f"Unknown trajectory profile: {self.profile}")

        q = self.q_start + p * dq
        qd = (dp_ds / T) * dq
        qdd = (d2p_ds2 / (T * T)) * dq
        return q, qd, qdd


def compute_minimum_duration(
    q_start: ArrayLike,
    q_goal: ArrayLike,
    profile: Literal["cubic", "quintic"] = "quintic",
    qd_max: ArrayLike = PANDA_QD_MAX,
    qdd_max: ArrayLike = PANDA_QDD_MAX,
    safety_factor: float = 0.85,
    min_duration: float = 0.25,
) -> float:
    """Compute minimum duration T satisfying joint velocity and acceleration limits."""
    dq = np.abs(np.asarray(q_goal, dtype=np.float64) - np.asarray(q_start, dtype=np.float64))
    v_lim = np.asarray(qd_max, dtype=np.float64) * safety_factor
    a_lim = np.asarray(qdd_max, dtype=np.float64) * safety_factor

    if profile == "cubic":
        # max |qd| = 1.5 * |dq| / T, max |qdd| = 6.0 * |dq| / T^2
        t_vel = float(np.max(1.5 * dq / v_lim))
        t_acc = float(np.max(np.sqrt(6.0 * dq / a_lim)))
    elif profile == "quintic":
        # max |qd| = 1.875 * |dq| / T, max |qdd| = (10 / sqrt(3)) * |dq| / T^2
        t_vel = float(np.max(1.875 * dq / v_lim))
        t_acc = float(np.max(np.sqrt((10.0 / np.sqrt(3.0)) * dq / a_lim)))
    else:
        raise ValueError(f"Unknown trajectory profile: {profile}")

    return max(min_duration, t_vel, t_acc)


def plan_joint_trajectory(
    q_start: ArrayLike,
    q_goal: ArrayLike,
    profile: Literal["cubic", "quintic"] = "quintic",
    duration: float | None = None,
    qd_max: ArrayLike = PANDA_QD_MAX,
    qdd_max: ArrayLike = PANDA_QDD_MAX,
    safety_factor: float = 0.85,
    min_duration: float = 0.25,
) -> JointTrajectory:
    """Create a smooth cubic or quintic trajectory enforcing velocity & acceleration limits."""
    q0 = np.asarray(q_start, dtype=np.float64).copy()
    qf = np.asarray(q_goal, dtype=np.float64).copy()

    if np.any(qf < PANDA_Q_MIN - 1e-5) or np.any(qf > PANDA_Q_MAX + 1e-5):
        raise ValueError("Goal joint configuration violates Panda joint limits.")
    qf = np.clip(qf, PANDA_Q_MIN, PANDA_Q_MAX)

    t_min = compute_minimum_duration(
        q0, qf, profile=profile, qd_max=qd_max, qdd_max=qdd_max,
        safety_factor=safety_factor, min_duration=min_duration
    )
    T = t_min if duration is None else max(float(duration), t_min)
    return JointTrajectory(q_start=q0, q_goal=qf, duration=T, profile=profile)
