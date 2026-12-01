#pragma once

#include <chrono>
#include <optional>
#include <string>
#include <vector>
#include <Eigen/Dense>

#include "ik_core/forward_kinematics.hpp"
#include "ik_core/jacobian.hpp"
#include "ik_core/robot_model.hpp"
#include "ik_core/transforms.hpp"

namespace ik_core {

struct IKOptions {
  int max_iterations = 200;
  double pos_tol = 1e-4;          // meters
  double rot_tol = 1e-3;          // radians
  bool use_tcp = false;
  std::optional<Eigen::Matrix4d> T_flange_tcp = std::nullopt;
  double q7_redundant = 0.0;      // Used by analytical Panda IK when q7 is specified
  bool sweep_q7_if_needed = true; // Search q7 grid if fixed q7 yields no valid branch
  bool enforce_joint_limits = true;
};

struct IKResult {
  bool success = false;
  Vector7d q = Vector7d::Zero();
  double computation_time_ms = 0.0;
  int iterations = 0;
  double pos_error = 0.0;
  double rot_error = 0.0;
  bool within_limits = false;
  double manipulability = 0.0;
  double joint_displacement = 0.0;
  std::string solver_name;
  std::string message;
  std::vector<Vector7d> candidate_solutions;
};

class IKSolver {
 public:
  explicit IKSolver(const PandaModel& model = default_panda_model()) : model_(model) {}
  virtual ~IKSolver() = default;

  virtual std::string name() const = 0;

  /// Solve IK for `T_target` starting from `q_init`, measuring pure computation time.
  IKResult solve(const Eigen::Matrix4d& T_target,
                 const Vector7d& q_init,
                 const IKOptions& options = IKOptions{}) const {
    if (!is_valid_transform(T_target, 1e-4)) {
      IKResult res;
      res.solver_name = name();
      res.q = q_init;
      res.message = "invalid_target_transform";
      return res;
    }

    const auto t0 = std::chrono::steady_clock::now();
    IKResult res = solve_impl(T_target, q_init, options);
    const auto t1 = std::chrono::steady_clock::now();

    res.solver_name = name();
    res.computation_time_ms =
        std::chrono::duration<double, std::milli>(t1 - t0).count();

    // Recompute exact final FK metrics consistently across all solvers
    const FKResult fk = panda_fk(res.q, model_, options.use_tcp, options.T_flange_tcp);
    const Vector6d err = pose_error_6d(fk.T_ee, T_target);
    res.pos_error = err.head<3>().norm();
    res.rot_error = err.tail<3>().norm();
    res.within_limits = model_.within_joint_limits(res.q, 1e-5);
    res.joint_displacement = (res.q - q_init).norm();
    const Matrix6x7d J = jacobian_from_fk(fk);
    res.manipulability = yoshikawa_manipulability(J);

    if (options.enforce_joint_limits && !res.within_limits) {
      res.success = false;
      if (res.message == "converged" || res.message.empty()) {
        res.message = "joint_limit_violation";
      }
    }
    return res;
  }

  const PandaModel& model() const { return model_; }

 protected:
  virtual IKResult solve_impl(const Eigen::Matrix4d& T_target,
                              const Vector7d& q_init,
                              const IKOptions& options) const = 0;

  PandaModel model_;
};

}  // namespace ik_core
