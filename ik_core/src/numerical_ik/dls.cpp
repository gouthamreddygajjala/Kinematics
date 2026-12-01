#include "ik_core/numerical_ik.hpp"

namespace ik_core {

IKResult DampedLeastSquaresIK::solve_impl(const Eigen::Matrix4d& T_target,
                                          const Vector7d& q_init,
                                          const IKOptions& options) const {
  const double lambda2 = lambda_ * lambda_;
  auto step_fn = [lambda2](const Vector7d& /*q*/, const Matrix6x7d& J,
                           const Vector6d& err, int /*iter*/) -> Vector7d {
    const Eigen::Matrix<double, 6, 6> A =
        J * J.transpose() + lambda2 * Eigen::Matrix<double, 6, 6>::Identity();
    const Vector6d y = A.ldlt().solve(err);
    return J.transpose() * y;
  };
  return run_iterative_loop(T_target, q_init, options, step_fn, true);
}

}  // namespace ik_core
