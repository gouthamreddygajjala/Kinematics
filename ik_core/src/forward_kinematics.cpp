#include "ik_core/forward_kinematics.hpp"

#include <cmath>
#include <stdexcept>

namespace ik_core {

std::vector<Eigen::Matrix4d> forward_kinematics_standard_dh(
    const std::vector<DHRow>& dh_table,
    const std::vector<double>& q,
    const std::optional<Eigen::Matrix4d>& T_base,
    const std::optional<Eigen::Matrix4d>& T_tool) {
  if (dh_table.size() != q.size()) {
    throw std::invalid_argument("DH table size does not match joint vector size.");
  }
  Eigen::Matrix4d T = T_base.value_or(Eigen::Matrix4d::Identity());
  std::vector<Eigen::Matrix4d> frames;
  frames.reserve(dh_table.size() + (T_tool.has_value() ? 1 : 0));

  for (size_t i = 0; i < dh_table.size(); ++i) {
    const auto& row = dh_table[i];
    T = T * standard_dh_transform(row.a, row.alpha, row.d, q[i] + row.theta_offset);
    frames.push_back(T);
  }
  if (T_tool.has_value()) {
    frames.push_back(T * (*T_tool));
  }
  return frames;
}

std::vector<Eigen::Matrix4d> forward_kinematics_modified_dh(
    const std::vector<DHRow>& mdh_table,
    const std::vector<double>& q,
    const std::optional<Eigen::Matrix4d>& T_base,
    const std::optional<Eigen::Matrix4d>& T_tool) {
  if (mdh_table.size() != q.size()) {
    throw std::invalid_argument("MDH table size does not match joint vector size.");
  }
  Eigen::Matrix4d T = T_base.value_or(Eigen::Matrix4d::Identity());
  std::vector<Eigen::Matrix4d> frames;
  frames.reserve(mdh_table.size() + (T_tool.has_value() ? 1 : 0));

  for (size_t i = 0; i < mdh_table.size(); ++i) {
    const auto& row = mdh_table[i];
    T = T * modified_dh_transform(row.a, row.alpha, row.d, q[i] + row.theta_offset);
    frames.push_back(T);
  }
  if (T_tool.has_value()) {
    frames.push_back(T * (*T_tool));
  }
  return frames;
}

FKResult panda_fk(const Vector7d& q,
                  const PandaModel& model,
                  bool use_tcp,
                  const std::optional<Eigen::Matrix4d>& T_flange_tcp) {
  FKResult res;
  Eigen::Matrix4d T = Eigen::Matrix4d::Identity();
  for (int i = 0; i < 7; ++i) {
    const auto& row = model.mdh_params[i];
    T = T * modified_dh_transform(row.a, row.alpha, row.d, q[i] + row.theta_offset);
    res.T_0_links[i] = T;
    res.joint_origins[i] = T.block<3, 1>(0, 3);
    res.joint_axes[i] = T.block<3, 1>(0, 2);
  }

  res.T_flange = res.T_0_links[6] * model.T_flange_from_joint7();
  const Eigen::Matrix4d T_f_tcp = T_flange_tcp.value_or(model.T_tcp_from_flange());
  res.T_tcp = res.T_flange * T_f_tcp;
  res.T_ee = use_tcp ? res.T_tcp : res.T_flange;
  return res;
}

Eigen::Matrix4d panda_fk_pose(const Vector7d& q,
                              const PandaModel& model,
                              bool use_tcp,
                              const std::optional<Eigen::Matrix4d>& T_flange_tcp) {
  return panda_fk(q, model, use_tcp, T_flange_tcp).T_ee;
}

Eigen::Matrix4d panda_urdf_fk_reference(const Vector7d& q, const PandaModel& model) {
  constexpr double kHalfPi = 3.14159265358979323846 / 2.0;
  struct UrdfJoint {
    Eigen::Vector3d xyz;
    double roll;
  };
  const std::array<UrdfJoint, 7> joints = {{
      {{0.0, 0.0, model.d1}, 0.0},
      {{0.0, 0.0, 0.0}, -kHalfPi},
      {{0.0, -model.d3, 0.0}, kHalfPi},
      {{model.a4, 0.0, 0.0}, kHalfPi},
      {{model.a5, model.d5, 0.0}, -kHalfPi},
      {{0.0, 0.0, 0.0}, kHalfPi},
      {{model.a7, 0.0, 0.0}, kHalfPi},
  }};

  Eigen::Matrix4d T = Eigen::Matrix4d::Identity();
  for (int i = 0; i < 7; ++i) {
    const Eigen::Matrix4d T_origin = make_transform(rot_x(joints[i].roll), joints[i].xyz);
    const Eigen::Matrix4d T_rot = make_transform(rot_z(q[i]), Eigen::Vector3d::Zero());
    T = T * T_origin * T_rot;
  }
  return T * model.T_flange_from_joint7();
}

}  // namespace ik_core
