#include "ik_core/numerical_ik.hpp"

namespace ik_core {

IKResult PseudoinverseIK::solve_impl(const Eigen::Matrix4d& T_target,
                                     const Vector7d& q_init,
                                     const IKOptions& options) const {
  auto step_fn = [this](const Vector7d& /*q*/, const Matrix6x7d& J,
                        const Vector6d& err, int /*iter*/) -> Vector7d {
    Eigen::JacobiSVD<Matrix6x7d> svd(J, Eigen::ComputeFullU | Eigen::ComputeFullV);
    const auto& s = svd.singularValues();
    const double cutoff = svd_tol_ * s[0];
    Eigen::Matrix<double, 7, 6> Sigma_pinv = Eigen::Matrix<double, 7, 6>::Zero();
    for (int i = 0; i < 6; ++i) {
      if (s[i] > cutoff && s[i] > 1e-12) {
        Sigma_pinv(i, i) = 1.0 / s[i];
      }
    }
    return svd.matrixV() * (Sigma_pinv * (svd.matrixU().transpose() * err));
  };
  return run_iterative_loop(T_target, q_init, options, step_fn, true);
}

}  // namespace ik_core
