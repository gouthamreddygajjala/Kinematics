#pragma once

#include <vector>
#include <Eigen/Dense>

#include "ik_core/robot_model.hpp"
#include "ik_core/solver_interface.hpp"
#include "ik_core/transforms.hpp"

namespace ik_core {

/// Parameters for a generic 6-DOF anthropomorphic arm with a spherical wrist
/// (Standard DH: a1=0, alpha1=pi/2; alpha2=0; alpha3=pi/2; alpha4=-pi/2; alpha5=pi/2; alpha6=0).
struct SphericalWrist6DOFParams {
  double d1 = 0.333;
  double a2 = 0.400;
  double a3 = 0.0;
  double d4 = 0.384;
  double d6 = 0.107;
  Eigen::Matrix<double, 6, 1> q_min =
      (Eigen::Matrix<double, 6, 1>() << -2.9, -1.8, -2.9, -2.9, -2.1, -2.9).finished();
  Eigen::Matrix<double, 6, 1> q_max =
      (Eigen::Matrix<double, 6, 1>() << 2.9, 1.8, 2.9, 2.9, 2.1, 2.9).finished();
};

/// Forward kinematics for the generic 6-DOF spherical-wrist robot.
Eigen::Matrix4d spherical_wrist_6dof_fk(
    const Eigen::Matrix<double, 6, 1>& q,
    const SphericalWrist6DOFParams& params = SphericalWrist6DOFParams{});

/// Analytical inverse kinematics for a 6-DOF spherical-wrist robot.
/// Returns all valid, joint-limit-filtered 6-DOF solutions (up to 8 branches).
std::vector<Eigen::Matrix<double, 6, 1>> solve_spherical_wrist_6dof(
    const Eigen::Matrix4d& T_target,
    const SphericalWrist6DOFParams& params = SphericalWrist6DOFParams{},
    bool filter_limits = true);

/// Closed-form geometric analytical IK for the 7-DOF Franka Emika Panda
/// for a fixed redundant joint angle q7.
/// Returns all valid branches (filtered by joint limits if requested).
std::vector<Vector7d> panda_analytical_ik_for_q7(
    const Eigen::Matrix4d& T_target,
    double q7,
    const PandaModel& model = default_panda_model(),
    bool use_tcp = false,
    const std::optional<Eigen::Matrix4d>& T_flange_tcp = std::nullopt,
    bool filter_limits = true);

/// Analytical IK solver for Franka Emika Panda implementing the common IKSolver interface.
/// Uses q7 redundancy resolution (specified q7 or q7 sweep) and ranks candidate branches
/// by joint displacement from q_init and distance from joint-limit boundaries.
class PandaAnalyticalIK : public IKSolver {
 public:
  explicit PandaAnalyticalIK(const PandaModel& model = default_panda_model())
      : IKSolver(model) {}

  std::string name() const override { return "analytical_panda"; }

 protected:
  IKResult solve_impl(const Eigen::Matrix4d& T_target,
                      const Vector7d& q_init,
                      const IKOptions& options) const override;
};

}  // namespace ik_core
