#pragma once

#include <Eigen/Dense>

namespace ik_core {

using Vector6d = Eigen::Matrix<double, 6, 1>;
using Vector7d = Eigen::Matrix<double, 7, 1>;
using Matrix6x7d = Eigen::Matrix<double, 6, 7>;

/// Wrap an angle (rad) into [-pi, pi].
double normalize_angle(double angle);

/// Wrap a 7-DOF joint vector into [-pi, pi].
Vector7d normalize_angles(const Vector7d& angles);

/// 3x3 skew-symmetric matrix [v]_x.
Eigen::Matrix3d skew(const Eigen::Vector3d& v);

/// Elementary 3x3 rotation matrices.
Eigen::Matrix3d rot_x(double theta);
Eigen::Matrix3d rot_y(double theta);
Eigen::Matrix3d rot_z(double theta);

/// Construct a 4x4 homogeneous transformation matrix from R and p.
Eigen::Matrix4d make_transform(const Eigen::Matrix3d& R, const Eigen::Vector3d& p);

/// Rigid-body inverse of a 4x4 homogeneous transformation matrix.
Eigen::Matrix4d invert_transform(const Eigen::Matrix4d& T);

/// Convert RPY (extrinsic XYZ: roll about X, pitch about Y, yaw about Z) to 3x3 R.
Eigen::Matrix3d rpy_to_matrix(double roll, double pitch, double yaw);

/// Convert 3x3 rotation matrix to [roll, pitch, yaw] (extrinsic XYZ).
Eigen::Vector3d matrix_to_rpy(const Eigen::Matrix3d& R);

/// Convert unit quaternion [x, y, z, w] (scalar-last) to 3x3 rotation matrix.
Eigen::Matrix3d quat_to_matrix(const Eigen::Vector4d& q_xyzw);

/// Convert 3x3 rotation matrix to unit quaternion [x, y, z, w] with w >= 0.
Eigen::Vector4d matrix_to_quat(const Eigen::Matrix3d& R);

/// Compute 3D axis-angle orientation error omega = theta * u in base frame,
/// such that exp([omega]_x) * R_current == R_target.
Eigen::Vector3d rotation_error_axis_angle(const Eigen::Matrix3d& R_current,
                                          const Eigen::Matrix3d& R_target);

/// Compute 6D spatial pose error [dp (3); domega (3)] in base frame.
Vector6d pose_error_6d(const Eigen::Matrix4d& T_current,
                       const Eigen::Matrix4d& T_target);

/// Standard Denavit-Hartenberg transform: Rz(theta) * Tz(d) * Tx(a) * Rx(alpha).
Eigen::Matrix4d standard_dh_transform(double a, double alpha, double d, double theta);

/// Modified (Craig) Denavit-Hartenberg transform: Rx(alpha) * Tx(a) * Rz(theta) * Tz(d).
Eigen::Matrix4d modified_dh_transform(double a, double alpha, double d, double theta);

/// Validate that T is a proper 4x4 SE(3) homogeneous transformation matrix.
bool is_valid_transform(const Eigen::Matrix4d& T, double tol = 1e-6);

}  // namespace ik_core
