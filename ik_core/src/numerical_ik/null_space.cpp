#include "ik_core/numerical_ik.hpp"

namespace ik_core {

IKResult NullSpaceIK::solve_impl(const Eigen::Matrix4d& T_target,
                                 const Vector7d& q_init,
                                 const IKOptions& options) const {
  const Vector7d q_mid = model_.q_mid();
  const Vector7d q_range = model_.q_range();
  const double lambda2 = lambda_ * lambda_;

  auto step_fn = [this, &q_mid, &q_range, lambda2](
                     const Vector7d& q, const Matrix6x7d& J,
                     const Vector6d& err, int /*iter*/) -> Vector7d {
    // Primary task via SVD damped pseudoinverse
    Eigen::JacobiSVD<Matrix6x7d> svd(J, Eigen::ComputeFullU | Eigen::ComputeFullV);
    const auto& s = svd.singularValues();
    Eigen::Matrix<double, 7, 6> Sigma_pinv = Eigen::Matrix<double, 7, 6>::Zero();
    for (int i = 0; i < 6; ++i) {
      Sigma_pinv(i, i) = s[i] / (s[i] * s[i] + lambda2);
    }
    const Eigen::Matrix<double, 7, 6> J_pinv =
        svd.matrixV() * (Sigma_pinv * svd.matrixU().transpose());
    const Vector7d dq_primary = J_pinv * err;

    // Secondary task: gradient of joint-limit avoidance potential
    // H(q) = 0.5 * sum_i ((q_i - q_mid_i) / q_range_i)^2 -> dq_0 = -k_null * grad(H)
    Vector7d dq_secondary;
    for (int i = 0; i < 7; ++i) {
      dq_secondary[i] = -k_null_ * (q[i] - q_mid[i]) / (q_range[i] * q_range[i]);
    }

    const Eigen::Matrix<double, 7, 7> N =
        Eigen::Matrix<double, 7, 7>::Identity() - J_pinv * J;
    return dq_primary + N * dq_secondary;
  };

  return run_iterative_loop(T_target, q_init, options, step_fn, true);
}

}  // namespace ik_core
