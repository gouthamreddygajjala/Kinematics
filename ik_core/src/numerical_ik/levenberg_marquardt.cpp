#include "ik_core/numerical_ik.hpp"

#include <algorithm>

namespace ik_core {

IKResult LevenbergMarquardtIK::solve_impl(const Eigen::Matrix4d& T_target,
                                          const Vector7d& q_init,
                                          const IKOptions& options) const {
  IKResult res;
  Vector7d q = options.enforce_joint_limits ? model_.clamp_joints(q_init) : q_init;
  double lambda = lambda_init_;

  for (int iter = 0; iter < options.max_iterations; ++iter) {
    const FKResult fk = panda_fk(q, model_, options.use_tcp, options.T_flange_tcp);
    const Vector6d err = pose_error_6d(fk.T_ee, T_target);
    if (is_converged(err, options)) {
      res.success = true;
      res.q = q;
      res.iterations = iter;
      res.message = "converged";
      return res;
    }

    const Matrix6x7d J = jacobian_from_fk(fk);
    const Eigen::Matrix<double, 7, 7> H = J.transpose() * J;
    const Vector7d g = J.transpose() * err;
    const double err_norm2 = err.squaredNorm();

    bool accepted = false;
    for (int trial = 0; trial < 8; ++trial) {
      const Eigen::Matrix<double, 7, 7> H_damped =
          H + lambda * Eigen::Matrix<double, 7, 7>::Identity();
      Vector7d dq = H_damped.ldlt().solve(g);
      if (!dq.allFinite()) {
        lambda *= 10.0;
        continue;
      }

      const double max_step = dq.cwiseAbs().maxCoeff();
      if (max_step > 0.5) {
        dq *= (0.5 / max_step);
      }

      Vector7d q_try = q + dq;
      if (options.enforce_joint_limits) {
        q_try = model_.clamp_joints(q_try);
      }

      const Eigen::Matrix4d T_try =
          panda_fk_pose(q_try, model_, options.use_tcp, options.T_flange_tcp);
      const Vector6d err_try = pose_error_6d(T_try, T_target);

      if (err_try.squaredNorm() < err_norm2) {
        q = q_try;
        lambda = std::max(1e-9, lambda * 0.3);
        accepted = true;
        break;
      } else {
        lambda = std::min(1e6, lambda * 5.0);
      }
    }

    if (!accepted && lambda >= 1e5) {
      break;  // Local minimum / unreachable
    }
  }

  const Eigen::Matrix4d T_final =
      panda_fk_pose(q, model_, options.use_tcp, options.T_flange_tcp);
  const Vector6d err_final = pose_error_6d(T_final, T_target);
  res.q = q;
  res.iterations = options.max_iterations;
  if (is_converged(err_final, options)) {
    res.success = true;
    res.message = "converged";
  } else {
    res.success = false;
    res.message = "max_iterations_exceeded";
  }
  return res;
}

}  // namespace ik_core
