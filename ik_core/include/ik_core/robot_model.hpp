#pragma once

#include <array>
#include <Eigen/Dense>
#include "ik_core/transforms.hpp"

namespace ik_core {

struct DHRow {
  double a;
  double alpha;
  double d;
  double theta_offset;
};

struct PandaModel {
  static constexpr int kNumJoints = 7;

  // Link geometry constants (m)
  double d1 = 0.333;
  double d3 = 0.316;
  double a4 = 0.0825;
  double d5 = 0.384;
  double a5 = -0.0825;
  double a7 = 0.088;
  double d_flange = 0.107;  // panda_joint8: link7 -> link8 (flange)

  // Hand / TCP offsets relative to flange (link8)
  double hand_yaw_offset = -3.14159265358979323846 / 4.0;
  double tcp_z_from_hand = 0.1034;

  // Modified DH parameters: (a_{i-1}, alpha_{i-1}, d_i, theta_offset)
  std::array<DHRow, 7> mdh_params;

  // Joint position limits (rad) - official FCI soft limits
  Vector7d q_min;
  Vector7d q_max;

  // Joint velocity limits (rad/s)
  Vector7d qd_max;

  // Joint acceleration limits (rad/s^2)
  Vector7d qdd_max;

  // Standard ready/home configuration (rad)
  Vector7d q_home;

  PandaModel();

  Vector7d q_mid() const { return 0.5 * (q_min + q_max); }
  Vector7d q_range() const { return q_max - q_min; }

  Eigen::Matrix4d T_flange_from_joint7() const;
  Eigen::Matrix4d T_hand_from_flange() const;
  Eigen::Matrix4d T_tcp_from_flange(double tcp_offset_z = -1.0) const;

  bool within_joint_limits(const Vector7d& q, double tol = 1e-6) const;
  Vector7d joint_limit_violation(const Vector7d& q) const;
  Vector7d clamp_joints(const Vector7d& q) const;
};

const PandaModel& default_panda_model();

}  // namespace ik_core
