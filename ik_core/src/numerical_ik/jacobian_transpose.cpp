#include "ik_core/numerical_ik.hpp"

#include <algorithm>

namespace ik_core {

IKResult JacobianTransposeIK::solve_impl(const Eigen::Matrix4d& T_target,
                                         const Vector7d& q_init,
                                         const IKOptions& options) const {
  auto step_fn = [this](const Vector7d& /*q*/, const Matrix6x7d& J,
                        const Vector6d& err, int /*iter*/) -> Vector7d {
    const Vector7d jt_e = J.transpose() * err;
    const Vector6d j_jt_e = J * jt_e;
    const double denom = j_jt_e.squaredNorm();
    if (denom < 1e-12) {
      return Vector7d::Zero();
    }
    const double alpha = std::min(max_alpha_, err.dot(j_jt_e) / denom);
    return alpha * jt_e;
  };
  return run_iterative_loop(T_target, q_init, options, step_fn, false);
}

}  // namespace ik_core
