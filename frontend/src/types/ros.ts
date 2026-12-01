export type ConnectionStatus = 'disconnected' | 'connecting' | 'connected';

export interface JointStateMsg {
  name: string[];
  position: number[];
  velocity: number[];
}

export interface PoseStampedMsg {
  header?: { frame_id?: string };
  pose: {
    position: { x: number; y: number; z: number };
    orientation: { x: number; y: number; z: number; w: number };
  };
}

export interface IKResultMsg {
  ok: boolean;
  success: boolean;
  q?: number[];
  computation_time_ms?: number;
  ipc_roundtrip_ms?: number;
  iterations?: number;
  pos_error?: number;
  rot_error?: number;
  within_limits?: boolean;
  manipulability?: number;
  joint_displacement?: number;
  solver_name?: string;
  message?: string;
  target?: {
    position: [number, number, number];
    quat_xyzw?: [number, number, number, number];
  };
}

export interface SolverBenchmarkStat {
  solver_name: string;
  num_trials: number;
  num_successes: number;
  success_rate: number;
  mean_time_ms: number;
  median_time_ms: number;
  p95_time_ms: number;
  mean_iterations: number;
  mean_pos_error: number;
  mean_rot_error: number;
  mean_joint_displacement: number;
  mean_manipulability: number;
  joint_limit_violations: number;
}

export interface BenchmarkResultMsg {
  ok: boolean;
  num_tasks?: number;
  ipc_roundtrip_ms?: number;
  results?: SolverBenchmarkStat[];
  error?: string;
}

export const SOLVER_OPTIONS = [
  { id: 'analytical_panda', label: 'Analytical Panda (Geometric)' },
  { id: 'levenberg_marquardt', label: 'Levenberg-Marquardt' },
  { id: 'newton_raphson', label: 'Newton-Raphson' },
  { id: 'adaptive_dls', label: 'Adaptive Damped Least Squares' },
  { id: 'dls', label: 'Damped Least Squares (DLS)' },
  { id: 'pseudoinverse', label: 'Jacobian Pseudoinverse (SVD)' },
  { id: 'null_space', label: 'Null-Space Projection IK' },
  { id: 'jacobian_transpose', label: 'Jacobian Transpose' },
] as const;

export const PANDA_Q_MIN = [-2.8973, -1.7628, -2.8973, -3.0718, -2.8973, -0.0175, -2.8973];
export const PANDA_Q_MAX = [2.8973, 1.7628, 2.8973, -0.0698, 2.8973, 3.7525, 2.8973];
export const PANDA_Q_HOME = [0.0, -0.785398, 0.0, -2.356194, 0.0, 1.570796, 0.785398];
