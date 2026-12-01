#pragma once

#include <optional>
#include <Eigen/Dense>

#include "ik_core/forward_kinematics.hpp"
#include "ik_core/robot_model.hpp"
#include "ik_core/transforms.hpp"

namespace ik_core {

/// Compute the 6x7 analytical geometric Jacobian in the base frame {0}.
/// Top 3 rows: linear velocity; Bottom 3 rows: angular velocity.
Matrix6x7d panda_jacobian(
    const Vector7d& q,
    const PandaModel& model = default_panda_model(),
    bool use_tcp = false,
    const std::optional<Eigen::Matrix4d>& T_flange_tcp = std::nullopt);

/// Compute the 6x7 geometric Jacobian directly from a precomputed FKResult.
Matrix6x7d jacobian_from_fk(const FKResult& fk);

/// Central finite-difference Jacobian for verification.
Matrix6x7d panda_numerical_jacobian(
    const Vector7d& q,
    const PandaModel& model = default_panda_model(),
    bool use_tcp = false,
    const std::optional<Eigen::Matrix4d>& T_flange_tcp = std::nullopt,
    double eps = 1e-7);

/// Yoshikawa manipulability index: sqrt(det(J * J^T)) = prod(sigma_i).
double yoshikawa_manipulability(const Matrix6x7d& J);

/// Minimum singular value sigma_6 of J.
double jacobian_min_singular_value(const Matrix6x7d& J);

/// Condition number sigma_1 / sigma_6 (returns +inf if sigma_6 <= 1e-12).
double jacobian_condition_number(const Matrix6x7d& J);

}  // namespace ik_core
