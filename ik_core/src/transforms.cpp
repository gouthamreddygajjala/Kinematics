#include "ik_core/transforms.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace ik_core {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;
constexpr double kEps = 1e-12;
}  // namespace

double normalize_angle(double angle) {
  double wrapped = std::fmod(angle + kPi, kTwoPi);
  if (wrapped < 0.0) {
    wrapped += kTwoPi;
  }
  return wrapped - kPi;
}

Vector7d normalize_angles(const Vector7d& angles) {
  Vector7d out;
  for (int i = 0; i < 7; ++i) {
    out[i] = normalize_angle(angles[i]);
  }
  return out;
}

Eigen::Matrix3d skew(const Eigen::Vector3d& v) {
  Eigen::Matrix3d S;
  S << 0.0, -v.z(), v.y(),
       v.z(), 0.0, -v.x(),
       -v.y(), v.x(), 0.0;
  return S;
}

Eigen::Matrix3d rot_x(double theta) {
  const double c = std::cos(theta);
  const double s = std::sin(theta);
  Eigen::Matrix3d R;
  R << 1.0, 0.0, 0.0,
       0.0, c, -s,
       0.0, s, c;
  return R;
}

Eigen::Matrix3d rot_y(double theta) {
  const double c = std::cos(theta);
  const double s = std::sin(theta);
  Eigen::Matrix3d R;
  R << c, 0.0, s,
       0.0, 1.0, 0.0,
       -s, 0.0, c;
  return R;
}

Eigen::Matrix3d rot_z(double theta) {
  const double c = std::cos(theta);
  const double s = std::sin(theta);
  Eigen::Matrix3d R;
  R << c, -s, 0.0,
       s, c, 0.0,
       0.0, 0.0, 1.0;
  return R;
}

Eigen::Matrix4d make_transform(const Eigen::Matrix3d& R, const Eigen::Vector3d& p) {
  Eigen::Matrix4d T = Eigen::Matrix4d::Identity();
  T.block<3, 3>(0, 0) = R;
  T.block<3, 1>(0, 3) = p;
  return T;
}

Eigen::Matrix4d invert_transform(const Eigen::Matrix4d& T) {
  const Eigen::Matrix3d R = T.block<3, 3>(0, 0);
  const Eigen::Vector3d p = T.block<3, 1>(0, 3);
  Eigen::Matrix4d T_inv = Eigen::Matrix4d::Identity();
  T_inv.block<3, 3>(0, 0) = R.transpose();
  T_inv.block<3, 1>(0, 3) = -R.transpose() * p;
  return T_inv;
}

Eigen::Matrix3d rpy_to_matrix(double roll, double pitch, double yaw) {
  return rot_z(yaw) * rot_y(pitch) * rot_x(roll);
}

Eigen::Vector3d matrix_to_rpy(const Eigen::Matrix3d& R) {
  const double sy = std::clamp(-R(2, 0), -1.0, 1.0);
  const double pitch = std::asin(sy);
  double roll = 0.0;
  double yaw = 0.0;
  if (std::abs(std::abs(sy) - 1.0) > 1e-9) {
    roll = std::atan2(R(2, 1), R(2, 2));
    yaw = std::atan2(R(1, 0), R(0, 0));
  } else {
    roll = std::atan2(-R(1, 2), R(1, 1));
    yaw = 0.0;
  }
  return Eigen::Vector3d(roll, pitch, yaw);
}

Eigen::Matrix3d quat_to_matrix(const Eigen::Vector4d& q_xyzw) {
  const double norm = q_xyzw.norm();
  if (norm < kEps) {
    throw std::invalid_argument("Zero-norm quaternion cannot be converted to rotation matrix.");
  }
  const Eigen::Vector4d q = q_xyzw / norm;
  const double x = q.x();
  const double y = q.y();
  const double z = q.z();
  const double w = q.w();

  Eigen::Matrix3d R;
  R << 1.0 - 2.0 * (y * y + z * z), 2.0 * (x * y - z * w), 2.0 * (x * z + y * w),
       2.0 * (x * y + z * w), 1.0 - 2.0 * (x * x + z * z), 2.0 * (y * z - x * w),
       2.0 * (x * z - y * w), 2.0 * (y * z + x * w), 1.0 - 2.0 * (x * x + y * y);
  return R;
}

Eigen::Vector4d matrix_to_quat(const Eigen::Matrix3d& R) {
  const double trace = R.trace();
  double x, y, z, w;
  if (trace > 0.0) {
    const double s = 2.0 * std::sqrt(trace + 1.0);
    w = 0.25 * s;
    x = (R(2, 1) - R(1, 2)) / s;
    y = (R(0, 2) - R(2, 0)) / s;
    z = (R(1, 0) - R(0, 1)) / s;
  } else if (R(0, 0) > R(1, 1) && R(0, 0) > R(2, 2)) {
    const double s = 2.0 * std::sqrt(1.0 + R(0, 0) - R(1, 1) - R(2, 2));
    w = (R(2, 1) - R(1, 2)) / s;
    x = 0.25 * s;
    y = (R(0, 1) + R(1, 0)) / s;
    z = (R(0, 2) + R(2, 0)) / s;
  } else if (R(1, 1) > R(2, 2)) {
    const double s = 2.0 * std::sqrt(1.0 + R(1, 1) - R(0, 0) - R(2, 2));
    w = (R(0, 2) - R(2, 0)) / s;
    x = (R(0, 1) + R(1, 0)) / s;
    y = 0.25 * s;
    z = (R(1, 2) + R(2, 1)) / s;
  } else {
    const double s = 2.0 * std::sqrt(1.0 + R(2, 2) - R(0, 0) - R(1, 1));
    w = (R(1, 0) - R(0, 1)) / s;
    x = (R(0, 2) + R(2, 0)) / s;
    y = (R(1, 2) + R(2, 1)) / s;
    z = 0.25 * s;
  }
  Eigen::Vector4d q(x, y, z, w);
  q.normalize();
  if (q.w() < 0.0) {
    q = -q;
  }
  return q;
}

Eigen::Vector3d rotation_error_axis_angle(const Eigen::Matrix3d& R_current,
                                          const Eigen::Matrix3d& R_target) {
  const Eigen::Matrix3d R_err = R_target * R_current.transpose();
  const double cos_theta = std::clamp(0.5 * (R_err.trace() - 1.0), -1.0, 1.0);
  const double theta = std::acos(cos_theta);

  if (theta < 1e-10) {
    return 0.5 * Eigen::Vector3d(R_err(2, 1) - R_err(1, 2),
                                 R_err(0, 2) - R_err(2, 0),
                                 R_err(1, 0) - R_err(0, 1));
  }

  if (std::abs(theta - kPi) < 1e-6) {
    Eigen::Vector3d diag = (0.5 * (R_err.diagonal() + Eigen::Vector3d::Ones())).cwiseMax(0.0);
    Eigen::Index idx = 0;
    diag.maxCoeff(&idx);
    Eigen::Vector3d axis = Eigen::Vector3d::Zero();
    axis[idx] = std::sqrt(diag[idx]);
    for (Eigen::Index j = 0; j < 3; ++j) {
      if (j != idx) {
        axis[j] = 0.5 * (R_err(idx, j) + R_err(j, idx)) / (2.0 * axis[idx]);
      }
    }
    axis.normalize();
    return theta * axis;
  }

  const Eigen::Vector3d skew_part(R_err(2, 1) - R_err(1, 2),
                                  R_err(0, 2) - R_err(2, 0),
                                  R_err(1, 0) - R_err(0, 1));
  return (theta / (2.0 * std::sin(theta))) * skew_part;
}

Vector6d pose_error_6d(const Eigen::Matrix4d& T_current,
                       const Eigen::Matrix4d& T_target) {
  Vector6d err;
  err.head<3>() = T_target.block<3, 1>(0, 3) - T_current.block<3, 1>(0, 3);
  err.tail<3>() = rotation_error_axis_angle(T_current.block<3, 3>(0, 0),
                                            T_target.block<3, 3>(0, 0));
  return err;
}

Eigen::Matrix4d standard_dh_transform(double a, double alpha, double d, double theta) {
  const double ct = std::cos(theta);
  const double st = std::sin(theta);
  const double ca = std::cos(alpha);
  const double sa = std::sin(alpha);
  Eigen::Matrix4d T;
  T << ct, -st * ca, st * sa, a * ct,
       st, ct * ca, -ct * sa, a * st,
       0.0, sa, ca, d,
       0.0, 0.0, 0.0, 1.0;
  return T;
}

Eigen::Matrix4d modified_dh_transform(double a, double alpha, double d, double theta) {
  const double ct = std::cos(theta);
  const double st = std::sin(theta);
  const double ca = std::cos(alpha);
  const double sa = std::sin(alpha);
  Eigen::Matrix4d T;
  T << ct, -st, 0.0, a,
       st * ca, ct * ca, -sa, -d * sa,
       st * sa, ct * sa, ca, d * ca,
       0.0, 0.0, 0.0, 1.0;
  return T;
}

bool is_valid_transform(const Eigen::Matrix4d& T, double tol) {
  if (!T.allFinite()) {
    return false;
  }
  const Eigen::Matrix3d R = T.block<3, 3>(0, 0);
  if (!(R.transpose() * R).isApprox(Eigen::Matrix3d::Identity(), tol)) {
    return false;
  }
  if (std::abs(R.determinant() - 1.0) > tol) {
    return false;
  }
  const Eigen::RowVector4d expected_bottom(0.0, 0.0, 0.0, 1.0);
  if (!T.row(3).isApprox(expected_bottom, tol)) {
    return false;
  }
  return true;
}

}  // namespace ik_core
