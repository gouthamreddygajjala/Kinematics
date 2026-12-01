"""MuJoCo simulation wrapper for the Franka Emika Panda 7-DOF arm."""

from __future__ import annotations

from pathlib import Path
from typing import Literal
import mujoco
import numpy as np
from numpy.typing import ArrayLike, NDArray

from sim.trajectory import JointTrajectory, PANDA_Q_HOME, plan_joint_trajectory

DEFAULT_MODEL_PATH = Path(__file__).resolve().parent / "models" / "panda.xml"


def _mat_to_quat_xyzw(R: NDArray[np.float64]) -> NDArray[np.float64]:
    """Convert 3x3 rotation matrix to [x, y, z, w] quaternion."""
    q_wxyz = np.zeros(4, dtype=np.float64)
    mujoco.mju_mat2Quat(q_wxyz, R.reshape(9))
    return np.array([q_wxyz[1], q_wxyz[2], q_wxyz[3], q_wxyz[0]], dtype=np.float64)


class PandaMuJoCoSim:
    """Headless-capable MuJoCo simulator for Franka Panda with trajectory execution."""

    def __init__(self, model_path: str | Path = DEFAULT_MODEL_PATH) -> None:
        self.model = mujoco.MjModel.from_xml_path(str(model_path))
        self.data = mujoco.MjData(self.model)

        self._flange_site_id = mujoco.mj_name2id(self.model, mujoco.mjtObj.mjOBJ_SITE, "flange")
        self._tcp_site_id = mujoco.mj_name2id(self.model, mujoco.mjtObj.mjOBJ_SITE, "tcp")
        self._target_body_id = mujoco.mj_name2id(self.model, mujoco.mjtObj.mjOBJ_BODY, "target_frame")
        self._target_mocap_id = (
            int(self.model.body_mocapid[self._target_body_id])
            if self._target_body_id >= 0
            else -1
        )

        self._active_traj: JointTrajectory | None = None
        self._traj_elapsed: float = 0.0
        self._q_hold: NDArray[np.float64] = PANDA_Q_HOME.copy()
        self.reset(PANDA_Q_HOME)

    @property
    def dt(self) -> float:
        return float(self.model.opt.timestep)

    @property
    def is_executing(self) -> bool:
        return self._active_traj is not None and self._traj_elapsed < self._active_traj.duration

    def reset(self, q: ArrayLike = PANDA_Q_HOME) -> None:
        """Reset simulation to joint configuration `q`."""
        q_arr = np.asarray(q, dtype=np.float64)
        if q_arr.shape != (7,):
            raise ValueError(f"Expected 7 joint angles, got {q_arr.shape}")
        mujoco.mj_resetData(self.model, self.data)
        self.data.qpos[:7] = q_arr
        self.data.qvel[:7] = 0.0
        self.data.ctrl[:7] = q_arr
        self._q_hold = q_arr.copy()
        self._active_traj = None
        self._traj_elapsed = 0.0
        mujoco.mj_forward(self.model, self.data)

    def set_joint_command(self, q_cmd: ArrayLike) -> None:
        """Set direct position actuator target (cancels any active trajectory)."""
        q_arr = np.asarray(q_cmd, dtype=np.float64)
        if q_arr.shape != (7,):
            raise ValueError(f"Expected 7 joint angles, got {q_arr.shape}")
        self._active_traj = None
        self._q_hold = q_arr.copy()
        self.data.ctrl[:7] = self._q_hold

    def command_trajectory(
        self,
        q_goal: ArrayLike,
        profile: Literal["cubic", "quintic"] = "quintic",
        duration: float | None = None,
    ) -> JointTrajectory:
        """Plan and start a smooth cubic/quintic trajectory from current position."""
        q_start = self.get_joint_positions()
        traj = plan_joint_trajectory(q_start, q_goal, profile=profile, duration=duration)
        self._active_traj = traj
        self._traj_elapsed = 0.0
        return traj

    def step(self, n_steps: int = 1) -> None:
        """Advance MuJoCo simulation by `n_steps` physics steps."""
        for _ in range(n_steps):
            if self._active_traj is not None:
                self._traj_elapsed += self.dt
                q_des, _, _ = self._active_traj.sample(self._traj_elapsed)
                self.data.ctrl[:7] = q_des
                if self._traj_elapsed >= self._active_traj.duration:
                    self._q_hold = self._active_traj.q_goal.copy()
                    self._active_traj = None
            else:
                self.data.ctrl[:7] = self._q_hold
            mujoco.mj_step(self.model, self.data)

    def run_until_settled(self, extra_time: float = 0.3) -> None:
        """Step simulation until active trajectory finishes plus settling time."""
        while self.is_executing:
            self.step(1)
        extra_steps = int(np.ceil(extra_time / self.dt))
        if extra_steps > 0:
            self.step(extra_steps)

    def set_target_pose_marker(self, pos: ArrayLike, quat_xyzw: ArrayLike) -> None:
        """Update visual target coordinate frame mocap body in MuJoCo."""
        if self._target_mocap_id < 0:
            return
        pos_arr = np.asarray(pos, dtype=np.float64)
        q = np.asarray(quat_xyzw, dtype=np.float64)
        q = q / np.linalg.norm(q)
        self.data.mocap_pos[self._target_mocap_id] = pos_arr
        # MuJoCo mocap_quat uses [w, x, y, z]
        self.data.mocap_quat[self._target_mocap_id] = np.array([q[3], q[0], q[1], q[2]])
        mujoco.mj_forward(self.model, self.data)

    def get_joint_positions(self) -> NDArray[np.float64]:
        return self.data.qpos[:7].copy()

    def get_joint_velocities(self) -> NDArray[np.float64]:
        return self.data.qvel[:7].copy()

    def _get_site_pose(self, site_id: int) -> tuple[NDArray[np.float64], NDArray[np.float64]]:
        pos = self.data.site_xpos[site_id].copy()
        R = self.data.site_xmat[site_id].reshape(3, 3).copy()
        quat_xyzw = _mat_to_quat_xyzw(R)
        return pos, quat_xyzw

    def get_flange_pose(self) -> tuple[NDArray[np.float64], NDArray[np.float64]]:
        """Return (pos [3], quat_xyzw [4]) of flange (panda_link8)."""
        return self._get_site_pose(self._flange_site_id)

    def get_tcp_pose(self) -> tuple[NDArray[np.float64], NDArray[np.float64]]:
        """Return (pos [3], quat_xyzw [4]) of gripper TCP."""
        return self._get_site_pose(self._tcp_site_id)

    def get_ee_matrix(self, use_tcp: bool = False) -> NDArray[np.float64]:
        """Return 4x4 homogeneous transform of flange or TCP in world frame."""
        site_id = self._tcp_site_id if use_tcp else self._flange_site_id
        T = np.eye(4, dtype=np.float64)
        T[:3, :3] = self.data.site_xmat[site_id].reshape(3, 3)
        T[:3, 3] = self.data.site_xpos[site_id]
        return T
