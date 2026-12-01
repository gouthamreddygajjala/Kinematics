#include "ik_core/numerical_ik.hpp"

namespace ik_core {

IKResult NewtonRaphsonIK::solve_impl(const Eigen::Matrix4d& T_target,
                                     const Vector7d& q_init,
                                     const IKOptions& options) const {
  auto step_fn = [this](const Vector7d& /*q*/, const Matrix6x7d& J,
                        const Vector6d& err, int /*iter*/) -> Vector7d {
    const Eigen::Matrix<double, 6, 6> A =
        J * J.transpose() + reg_ * Eigen::Matrix<double, 6, 6>::Identity();
    return J.transpose() * A.ldlt().solve(err);
  };
  return run_iterative_loop(T_target, q_init, options, step_fn, true);
}

}  // namespace ik_core
