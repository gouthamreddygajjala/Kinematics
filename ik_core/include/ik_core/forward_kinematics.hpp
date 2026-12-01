#pragma once

#include <array>
#include <optional>
#include <vector>
#include <Eigen/Dense>

#include "ik_core/robot_model.hpp"
#include "ik_core/transforms.hpp"

namespace ik_core {

struct FKResult {
  std::array<Eigen::Matrix4d, 7> T_0_links;  // [T_0_1, ..., T_0_7]
  Eigen::Matrix4d T_flange;                  // T_0_flange (panda_link8)
  Eigen::Matrix4d T_tcp;                     // T_0_tcp (flange * T_flange_tcp)
  Eigen::Matrix4d T_ee;                      // Selected end-effector (flange or tcp)
  std::array<Eigen::Vector3d, 7> joint_origins;
  std::array<Eigen::Vector3d, 7> joint_axes;
};

/// Generic Standard DH forward kinematics chain.
std::vector<Eigen::Matrix4d> forward_kinematics_standard_dh(
    const std::vector<DHRow>& dh_table,
    const std::vector<double>& q,
    const std::optional<Eigen::Matrix4d>& T_base = std::nullopt,
    const std::optional<Eigen::Matrix4d>& T_tool = std::nullopt);

/// Generic Modified DH forward kinematics chain.
std::vector<Eigen::Matrix4d> forward_kinematics_modified_dh(
    const std::vector<DHRow>& mdh_table,
    const std::vector<double>& q,
    const std::optional<Eigen::Matrix4d>& T_base = std::nullopt,
    const std::optional<Eigen::Matrix4d>& T_tool = std::nullopt);

/// Panda-specific forward kinematics returning link frames, flange, TCP, origins, and axes.
FKResult panda_fk(const Vector7d& q,
                  const PandaModel& model = default_panda_model(),
                  bool use_tcp = false,
                  const std::optional<Eigen::Matrix4d>& T_flange_tcp = std::nullopt);

/// Convenience function returning the 4x4 end-effector pose.
Eigen::Matrix4d panda_fk_pose(const Vector7d& q,
                              const PandaModel& model = default_panda_model(),
                              bool use_tcp = false,
                              const std::optional<Eigen::Matrix4d>& T_flange_tcp = std::nullopt);

/// Direct URDF-origin chain FK (from panda.urdf) for independent cross-checking.
Eigen::Matrix4d panda_urdf_fk_reference(const Vector7d& q,
                                        const PandaModel& model = default_panda_model());

}  // namespace ik_core
