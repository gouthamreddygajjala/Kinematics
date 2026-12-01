#include "ik_core/numerical_ik.hpp"

#include <algorithm>

namespace ik_core {

bool NumericalIKBase::is_converged(const Vector6d& err, const IKOptions& options) const {
  return err.head<3>().norm() <= options.pos_tol &&
         err.tail<3>().norm() <= options.rot_tol;
}

IKResult NumericalIKBase::run_iterative_loop(const Eigen::Matrix4d& T_target,
                                             const Vector7d& q_init,
                                             const IKOptions& options,
                                             const StepFn& step_fn,
                                             bool use_line_search) const {
  IKResult res;
  Vector7d q = options.enforce_joint_limits ? model_.clamp_joints(q_init) : q_init;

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
    Vector7d dq = step_fn(q, J, err, iter);
    if (!dq.allFinite()) {
      res.success = false;
      res.q = q;
      res.iterations = iter + 1;
      res.message = "numerical_instability";
      return res;
    }

    // Clamp maximum per-joint step to keep iterations stable
    const double max_step = dq.cwiseAbs().maxCoeff();
    if (max_step > 0.5) {
      dq *= (0.5 / max_step);
    }

    if (use_line_search) {
      const double err_norm2 = err.squaredNorm();
      double alpha = 1.0;
      bool accepted = false;
      for (int ls = 0; ls < 8; ++ls) {
        Vector7d q_try = q + alpha * dq;
        if (options.enforce_joint_limits) {
          q_try = model_.clamp_joints(q_try);
        }
        const Eigen::Matrix4d T_try =
            panda_fk_pose(q_try, model_, options.use_tcp, options.T_flange_tcp);
        const Vector6d err_try = pose_error_6d(T_try, T_target);
        if (err_try.squaredNorm() < err_norm2) {
          q = q_try;
          accepted = true;
          break;
        }
        alpha *= 0.5;
      }
      if (!accepted) {
        q = q + 0.1 * dq;
        if (options.enforce_joint_limits) {
          q = model_.clamp_joints(q);
        }
      }
    } else {
      q = q + dq;
      if (options.enforce_joint_limits) {
        q = model_.clamp_joints(q);
      }
    }
  }

  // Final check after last iteration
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
