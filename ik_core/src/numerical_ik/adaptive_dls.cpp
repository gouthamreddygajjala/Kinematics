#include "ik_core/numerical_ik.hpp"

#include <cmath>

namespace ik_core {

IKResult AdaptiveDampedLeastSquaresIK::solve_impl(const Eigen::Matrix4d& T_target,
                                                  const Vector7d& q_init,
                                                  const IKOptions& options) const {
  auto step_fn = [this](const Vector7d& /*q*/, const Matrix6x7d& J,
                        const Vector6d& err, int /*iter*/) -> Vector7d {
    Eigen::JacobiSVD<Matrix6x7d> svd(J, Eigen::ComputeFullU | Eigen::ComputeFullV);
    const auto& s = svd.singularValues();
    const double sigma_min = s[5];

    double lambda2 = 1e-8;
    if (sigma_min < sigma_thresh_) {
      const double ratio = sigma_min / sigma_thresh_;
      lambda2 = (lambda_max_ * lambda_max_) * (1.0 - ratio * ratio);
    }

    Eigen::Matrix<double, 7, 6> D = Eigen::Matrix<double, 7, 6>::Zero();
    for (int i = 0; i < 6; ++i) {
      D(i, i) = s[i] / (s[i] * s[i] + lambda2);
    }
    return svd.matrixV() * (D * (svd.matrixU().transpose() * err));
  };
  return run_iterative_loop(T_target, q_init, options, step_fn, true);
}

}  // namespace ik_core
