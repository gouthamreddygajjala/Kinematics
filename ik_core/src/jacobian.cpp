#include "ik_core/jacobian.hpp"

#include <limits>

namespace ik_core {

Matrix6x7d jacobian_from_fk(const FKResult& fk) {
  Matrix6x7d J;
  const Eigen::Vector3d p_ee = fk.T_ee.block<3, 1>(0, 3);
  for (int i = 0; i < 7; ++i) {
    const Eigen::Vector3d& z_i = fk.joint_axes[i];
    const Eigen::Vector3d& p_i = fk.joint_origins[i];
    J.block<3, 1>(0, i) = z_i.cross(p_ee - p_i);
    J.block<3, 1>(3, i) = z_i;
  }
  return J;
}

Matrix6x7d panda_jacobian(const Vector7d& q,
                          const PandaModel& model,
                          bool use_tcp,
                          const std::optional<Eigen::Matrix4d>& T_flange_tcp) {
  const FKResult fk = panda_fk(q, model, use_tcp, T_flange_tcp);
  return jacobian_from_fk(fk);
}

Matrix6x7d panda_numerical_jacobian(const Vector7d& q,
                                    const PandaModel& model,
                                    bool use_tcp,
                                    const std::optional<Eigen::Matrix4d>& T_flange_tcp,
                                    double eps) {
  Matrix6x7d J_num;
  for (int i = 0; i < 7; ++i) {
    Vector7d q_plus = q;
    Vector7d q_minus = q;
    q_plus[i] += eps;
    q_minus[i] -= eps;

    const Eigen::Matrix4d T_plus = panda_fk_pose(q_plus, model, use_tcp, T_flange_tcp);
    const Eigen::Matrix4d T_minus = panda_fk_pose(q_minus, model, use_tcp, T_flange_tcp);

    // Linear velocity column
    J_num.block<3, 1>(0, i) =
        (T_plus.block<3, 1>(0, 3) - T_minus.block<3, 1>(0, 3)) / (2.0 * eps);

    // Angular velocity column: log(R_plus * R_minus^T) / (2 * eps)
    const Eigen::Vector3d domega = rotation_error_axis_angle(
        T_minus.block<3, 3>(0, 0), T_plus.block<3, 3>(0, 0));
    J_num.block<3, 1>(3, i) = domega / (2.0 * eps);
  }
  return J_num;
}

double yoshikawa_manipulability(const Matrix6x7d& J) {
  Eigen::JacobiSVD<Matrix6x7d> svd(J);
  const auto& s = svd.singularValues();
  double prod = 1.0;
  for (int i = 0; i < s.size(); ++i) {
    prod *= s[i];
  }
  return prod;
}

double jacobian_min_singular_value(const Matrix6x7d& J) {
  Eigen::JacobiSVD<Matrix6x7d> svd(J);
  const auto& s = svd.singularValues();
  return s[s.size() - 1];
}

double jacobian_condition_number(const Matrix6x7d& J) {
  Eigen::JacobiSVD<Matrix6x7d> svd(J);
  const auto& s = svd.singularValues();
  const double s_max = s[0];
  const double s_min = s[s.size() - 1];
  if (s_min <= 1e-12) {
    return std::numeric_limits<double>::infinity();
  }
  return s_max / s_min;
}

}  // namespace ik_core
