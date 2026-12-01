#include "ik_core/robot_model.hpp"

#include <cmath>

namespace ik_core {

namespace {
constexpr double kHalfPi = 3.14159265358979323846 / 2.0;
}  // namespace

PandaModel::PandaModel() {
  mdh_params = {{
      {0.0, 0.0, d1, 0.0},
      {0.0, -kHalfPi, 0.0, 0.0},
      {0.0, kHalfPi, d3, 0.0},
      {a4, kHalfPi, 0.0, 0.0},
      {a5, -kHalfPi, d5, 0.0},
      {0.0, kHalfPi, 0.0, 0.0},
      {a7, kHalfPi, 0.0, 0.0},
  }};

  q_min << -2.8973, -1.7628, -2.8973, -3.0718, -2.8973, -0.0175, -2.8973;
  q_max <<  2.8973,  1.7628,  2.8973, -0.0698,  2.8973,  3.7525,  2.8973;
  qd_max << 2.1750, 2.1750, 2.1750, 2.1750, 2.6100, 2.6100, 2.6100;
  qdd_max << 15.0, 7.5, 10.0, 12.5, 15.0, 20.0, 20.0;
  q_home << 0.0, -0.785398, 0.0, -2.356194, 0.0, 1.570796, 0.785398;
}

Eigen::Matrix4d PandaModel::T_flange_from_joint7() const {
  return make_transform(Eigen::Matrix3d::Identity(), Eigen::Vector3d(0.0, 0.0, d_flange));
}

Eigen::Matrix4d PandaModel::T_hand_from_flange() const {
  return make_transform(rot_z(hand_yaw_offset), Eigen::Vector3d::Zero());
}

Eigen::Matrix4d PandaModel::T_tcp_from_flange(double tcp_offset_z) const {
  const double z = (tcp_offset_z < 0.0) ? tcp_z_from_hand : tcp_offset_z;
  return make_transform(rot_z(hand_yaw_offset), Eigen::Vector3d(0.0, 0.0, z));
}

bool PandaModel::within_joint_limits(const Vector7d& q, double tol) const {
  for (int i = 0; i < kNumJoints; ++i) {
    if (q[i] < q_min[i] - tol || q[i] > q_max[i] + tol) {
      return false;
    }
  }
  return true;
}

Vector7d PandaModel::joint_limit_violation(const Vector7d& q) const {
  Vector7d viol;
  for (int i = 0; i < kNumJoints; ++i) {
    const double low = std::max(q_min[i] - q[i], 0.0);
    const double high = std::max(q[i] - q_max[i], 0.0);
    viol[i] = std::max(low, high);
  }
  return viol;
}

Vector7d PandaModel::clamp_joints(const Vector7d& q) const {
  return q.cwiseMax(q_min).cwiseMin(q_max);
}

const PandaModel& default_panda_model() {
  static const PandaModel instance;
  return instance;
}

}  // namespace ik_core
