#pragma once

#include <functional>
#include <string>
#include <Eigen/Dense>

#include "ik_core/robot_model.hpp"
#include "ik_core/solver_interface.hpp"
#include "ik_core/transforms.hpp"

namespace ik_core {

/// Shared helper for iterative numerical IK solvers.
/// Evaluates FK, 6D pose error, convergence criteria, and joint-limit clamping.
class NumericalIKBase : public IKSolver {
 public:
  using IKSolver::IKSolver;

 protected:
  /// Step function signature: given current (q, J, err_6d, iter), returns delta_q.
  /// If `step_accepted` is set to false, the base loop will not advance q (used by LM).
  using StepFn = std::function<Vector7d(
      const Vector7d& q, const Matrix6x7d& J, const Vector6d& err, int iter)>;

  IKResult run_iterative_loop(const Eigen::Matrix4d& T_target,
                              const Vector7d& q_init,
                              const IKOptions& options,
                              const StepFn& step_fn,
                              bool use_line_search = false) const;

  bool is_converged(const Vector6d& err, const IKOptions& options) const;
};

/// 1. Jacobian Transpose IK with optimal steepest-descent step size.
class JacobianTransposeIK : public NumericalIKBase {
 public:
  explicit JacobianTransposeIK(const PandaModel& model = default_panda_model(),
                               double max_alpha = 0.5)
      : NumericalIKBase(model), max_alpha_(max_alpha) {}
  std::string name() const override { return "jacobian_transpose"; }

 protected:
  IKResult solve_impl(const Eigen::Matrix4d& T_target,
                      const Vector7d& q_init,
                      const IKOptions& options) const override;
  double max_alpha_;
};

/// 2. Jacobian Pseudoinverse IK using SVD with singular-value cutoff.
class PseudoinverseIK : public NumericalIKBase {
 public:
  explicit PseudoinverseIK(const PandaModel& model = default_panda_model(),
                           double svd_tol = 1e-4)
      : NumericalIKBase(model), svd_tol_(svd_tol) {}
  std::string name() const override { return "pseudoinverse"; }

 protected:
  IKResult solve_impl(const Eigen::Matrix4d& T_target,
                      const Vector7d& q_init,
                      const IKOptions& options) const override;
  double svd_tol_;
};

/// 3. Damped Least Squares (DLS) IK with fixed damping lambda.
class DampedLeastSquaresIK : public NumericalIKBase {
 public:
  explicit DampedLeastSquaresIK(const PandaModel& model = default_panda_model(),
                                double lambda = 0.05)
      : NumericalIKBase(model), lambda_(lambda) {}
  std::string name() const override { return "dls"; }

 protected:
  IKResult solve_impl(const Eigen::Matrix4d& T_target,
                      const Vector7d& q_init,
                      const IKOptions& options) const override;
  double lambda_;
};

/// 4. Adaptive Damped Least Squares IK (singular-value dependent damping).
class AdaptiveDampedLeastSquaresIK : public NumericalIKBase {
 public:
  explicit AdaptiveDampedLeastSquaresIK(const PandaModel& model = default_panda_model(),
                                        double lambda_max = 0.15,
                                        double sigma_thresh = 0.05)
      : NumericalIKBase(model), lambda_max_(lambda_max), sigma_thresh_(sigma_thresh) {}
  std::string name() const override { return "adaptive_dls"; }

 protected:
  IKResult solve_impl(const Eigen::Matrix4d& T_target,
                      const Vector7d& q_init,
                      const IKOptions& options) const override;
  double lambda_max_;
  double sigma_thresh_;
};

/// 5. Newton-Raphson IK with Armijo backtracking line search.
class NewtonRaphsonIK : public NumericalIKBase {
 public:
  explicit NewtonRaphsonIK(const PandaModel& model = default_panda_model(),
                           double reg = 1e-6)
      : NumericalIKBase(model), reg_(reg) {}
  std::string name() const override { return "newton_raphson"; }

 protected:
  IKResult solve_impl(const Eigen::Matrix4d& T_target,
                      const Vector7d& q_init,
                      const IKOptions& options) const override;
  double reg_;
};

/// 6. Levenberg-Marquardt IK with trust-region lambda adaptation.
class LevenbergMarquardtIK : public NumericalIKBase {
 public:
  explicit LevenbergMarquardtIK(const PandaModel& model = default_panda_model(),
                                double lambda_init = 1e-3)
      : NumericalIKBase(model), lambda_init_(lambda_init) {}
  std::string name() const override { return "levenberg_marquardt"; }

 protected:
  IKResult solve_impl(const Eigen::Matrix4d& T_target,
                      const Vector7d& q_init,
                      const IKOptions& options) const override;
  double lambda_init_;
};

/// 7. Null-space-based IK (primary pose task + secondary joint-limit avoidance).
class NullSpaceIK : public NumericalIKBase {
 public:
  explicit NullSpaceIK(const PandaModel& model = default_panda_model(),
                       double lambda = 0.02,
                       double k_null = 0.5)
      : NumericalIKBase(model), lambda_(lambda), k_null_(k_null) {}
  std::string name() const override { return "null_space"; }

 protected:
  IKResult solve_impl(const Eigen::Matrix4d& T_target,
                      const Vector7d& q_init,
                      const IKOptions& options) const override;
  double lambda_;
  double k_null_;
};

}  // namespace ik_core
