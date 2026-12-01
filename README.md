<<<<<<< HEAD
# Franka Emika Panda 7-DOF IK Benchmarking & MuJoCo Visualization

A complete inverse kinematics benchmarking and interactive visualization platform for the 7-DOF Franka Emika Panda robotic arm, combining:
- **C++17 `ik_core` library** (Eigen3 only — zero ROS 2, MoveIt, KDL, or Pinocchio dependencies) with `pybind11` bindings
- **Standalone C++ ZeroMQ IK worker** (`build/ik_worker`)
- **MuJoCo 3D physics simulation** (`sim/models/panda.xml`, `sim/mujoco_sim.py`, `sim/trajectory.py`)
- **ROS 2 Humble orchestration** (`ros2_ws/src/panda_ik_control/`)
- **React + TypeScript + Three.js WebSocket dashboard** (`frontend/`)

---

## Architecture

```
Browser GUI (React + TS + Three.js)
        │  WebSocket (rosbridge v2 JSON protocol on ws://localhost:9090)
        ▼
ROS 2 Humble (panda_ik_control)
  ├── rosbridge_ws_node  (or rosbridge_server if ros-humble-rosbridge-suite is installed)
  ├── mujoco_sim_node    (owns MuJoCo Panda simulation & cubic/quintic trajectory execution)
  └── ik_bridge_node     (stateless ROS 2 <-> ZeroMQ bridge; no IK math inside)
        │  ZeroMQ REQ/REP (tcp://127.0.0.1:5555)
        ▼
Standalone C++ IK Worker (build/ik_worker)
        │  links
        ▼
C++17 ik_core Library (FK, Jacobian, Analytical IK, 7 Numerical IK, Benchmark)
```

---

## Mathematical Formulations

### 1. Forward Kinematics & Geometric Jacobian
- **Modified Denavit-Hartenberg (Craig)** per joint $i$:
  $$T_i^{i-1}(q_i) = \text{Rot}_x(\alpha_{i-1})\,\text{Trans}_x(a_{i-1})\,\text{Rot}_z(q_i)\,\text{Trans}_z(d_i)$$
  with official Franka Panda parameters ($d_1 = 0.333$, $d_3 = 0.316$, $a_4 = 0.0825$, $a_5 = -0.0825$, $d_5 = 0.384$, $a_7 = 0.088$, $d_{\text{flange}} = 0.107\text{ m}$).
- **Analytical Geometric Jacobian** ($6 \times 7$ in base frame):
  $$J_i(q) = \begin{bmatrix} z_i \times (p_{\text{ee}} - p_i) \\ z_i \end{bmatrix}$$
- **6D Pose Error**:
  $$e = \begin{bmatrix} p_{\text{target}} - p_{\text{current}} \\ \log(R_{\text{target}} R_{\text{current}}^T)^\vee \end{bmatrix}$$

### 2. Analytical Inverse Kinematics
- **Generic 6-DOF Spherical-Wrist IK** (`solve_spherical_wrist_6dof`): Decouples wrist center $p_w = p_{\text{ee}} - d_6 z_6$ for $(\theta_1, \theta_2, \theta_3)$ and solves $R_3^6 = (R_0^3)^T R_0^6$ via ZYZ wrist decomposition for $(\theta_4, \theta_5, \theta_6)$.
- **Panda-Specific Geometric Analytical IK** (`PandaAnalyticalIK`): Because the Panda has non-zero elbow offsets ($a_4 = 0.0825, a_5 = -0.0825$) and non-zero wrist offset ($a_7 = 0.088$), it does **not** have a spherical wrist. Given redundant angle $q_7$:
  1. $T_0^6 = T_0^7 (T_6^7(q_7))^{-1}$ gives $p_6 = p_5$ and $R_0^6$.
  2. Distance $D = \|p_6 - p_2\|$ solves $q_4$ via the Law of Cosines on triangle $(p_2, p_4, p_6)$.
  3. Expressing $(p_2 - p_6)$ in frame $\{6\}$ yields $v_x \sin q_6 + v_y \cos q_6 = p_{26,y}^{(4)}$ for $q_6$.
  4. Projecting $(p_2 - p_6)$ into frame $\{5\}$ yields $q_5 = \text{atan2}(-u_y/p_{26,x}^{(4)}, u_x/p_{26,x}^{(4)})$.
  5. $R_0^3 = R_0^7 (R_3^7)^{-1}$ yields two shoulder branches for $(q_1, q_2, q_3)$.
  6. Candidates are filtered by joint limits, verified against FK, and ranked by displacement + joint-limit margin.

### 3. Numerical Inverse Kinematics (7 Solvers)
1. **Jacobian Transpose** (`jacobian_transpose`): $\Delta q = \alpha J^T e$ with optimal steepest-descent step $\alpha = \min(\alpha_{\max}, \frac{\langle e, J J^T e\rangle}{\|J J^T e\|^2})$.
2. **Jacobian Pseudoinverse (SVD)** (`pseudoinverse`): $\Delta q = V \Sigma^+ U^T e$ with singular-value cutoff $\sigma_i > \epsilon \sigma_1$.
3. **Damped Least Squares** (`dls`): $\Delta q = J^T (J J^T + \lambda^2 I)^{-1} e$.
4. **Adaptive Damped Least Squares** (`adaptive_dls`): Singularity-robust damping $\lambda^2(\sigma_{\min}) = \lambda_{\max}^2 (1 - (\sigma_{\min}/\sigma_0)^2)$ when $\sigma_{\min} < \sigma_0$.
5. **Newton-Raphson** (`newton_raphson`): Regularized inverse step with Armijo backtracking line search on $\frac{1}{2}\|e(q)\|^2$.
6. **Levenberg-Marquardt** (`levenberg_marquardt`): Trust-region solver $(J^T J + \lambda I)\Delta q = J^T e$ with adaptive $\lambda$ accept/reject updates.
7. **Null-Space Projection IK** (`null_space`): $\Delta q = J^+ e + (I - J^+ J)\dot{q}_0$ optimizing joint-limit avoidance in the null space.

---

## Build & Installation

### 1. Build C++ `ik_core`, `ik_core_cpp` (pybind11), and `ik_worker`
```bash
cmake -S ik_core -B build -DPYTHON_EXECUTABLE=/usr/bin/python3
cmake --build build -j4
```

### 2. Build ROS 2 Humble Package (`panda_ik_control`)
```bash
source /opt/ros/humble/setup.bash
cd ros2_ws
colcon build --symlink-install
cd ..
```

### 3. Install & Build Frontend (`frontend/`)
```bash
cd frontend
npm install
npm run build
cd ..
```

---

## Running Automated Tests

Run all 25 unit, MuJoCo, ZeroMQ worker, and end-to-end ROS 2 + WebSocket tests:
```bash
PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python3 -m pytest tests/ -v
```

---

## Launching the Full System

### Terminal 1: Launch C++ IK Worker + MuJoCo Sim + ROS 2 Nodes + WebSocket Bridge
```bash
source /opt/ros/humble/setup.bash
source ros2_ws/install/setup.bash
export PANDA_IK_PROJECT_ROOT=$(pwd)
ros2 launch panda_ik_control panda_ik_system.launch.py
```
Optional arguments:
- `use_viewer:=true` to also open the native MuJoCo 3D viewer window.
- `use_rosbridge_suite:=true` if `ros-humble-rosbridge-suite` is installed via `apt`.

### Terminal 2: Launch Browser Dashboard
```bash
cd frontend
npm run dev
```
Open `http://localhost:5173` in your browser.
=======
# Kinematics
>>>>>>> 74b89e8f9554a28b9ff58364f30a52e00a93e804
