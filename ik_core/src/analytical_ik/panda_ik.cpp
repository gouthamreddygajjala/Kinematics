#include "ik_core/analytical_ik.hpp"

#include <algorithm>
#include <cmath>

namespace ik_core {

namespace {
constexpr double kPi = 3.14159265358979323846;

bool is_duplicate_solution(const std::vector<Vector7d>& sols, const Vector7d& q) {
  for (const auto& s : sols) {
    if ((s - q).norm() < 1e-5) {
      return true;
    }
  }
  return false;
}
}  // namespace

std::vector<Vector7d> panda_analytical_ik_for_q7(
    const Eigen::Matrix4d& T_target,
    double q7,
    const PandaModel& model,
    bool use_tcp,
    const std::optional<Eigen::Matrix4d>& T_flange_tcp,
    bool filter_limits) {
  std::vector<Vector7d> solutions;
  const double q7_wrapped = normalize_angle(q7);
  if (filter_limits &&
      (q7_wrapped < model.q_min[6] - 1e-6 || q7_wrapped > model.q_max[6] + 1e-6)) {
    return solutions;
  }

  // Convert target to flange frame (panda_link8)
  Eigen::Matrix4d T_0_flange = T_target;
  if (use_tcp) {
    const Eigen::Matrix4d T_f_tcp = T_flange_tcp.value_or(model.T_tcp_from_flange());
    T_0_flange = T_target * invert_transform(T_f_tcp);
  }

  // Frame 7 (panda_link7)
  const Eigen::Matrix4d T_0_7 = T_0_flange * invert_transform(model.T_flange_from_joint7());

  // Frame 6 (origin coincides with frame 5 since a_6 = 0, d_6 = 0)
  const auto& row7 = model.mdh_params[6];
  const Eigen::Matrix4d T_6_7 =
      modified_dh_transform(row7.a, row7.alpha, row7.d, q7_wrapped + row7.theta_offset);
  const Eigen::Matrix4d T_0_6 = T_0_7 * invert_transform(T_6_7);

  const Eigen::Vector3d p_6 = T_0_6.block<3, 1>(0, 3);
  const Eigen::Matrix3d R_0_6 = T_0_6.block<3, 3>(0, 0);
  const Eigen::Matrix3d R_0_7 = T_0_7.block<3, 3>(0, 0);

  // Shoulder center p_2 = [0, 0, d1]^T
  const Eigen::Vector3d p_2(0.0, 0.0, model.d1);
  const Eigen::Vector3d p_26 = p_6 - p_2;
  const double D = p_26.norm();

  // Triangle (p_2, p_4, p_6) side lengths and fixed angular offsets
  const double L_24 = std::hypot(model.d3, model.a4);
  const double L_46 = std::hypot(model.d5, std::abs(model.a5));
  const double phi_24 = std::atan2(model.a4, model.d3);
  const double phi_46 = std::atan2(std::abs(model.a5), model.d5);

  const double cos_gamma_raw = (L_24 * L_24 + L_46 * L_46 - D * D) / (2.0 * L_24 * L_46);
  if (cos_gamma_raw < -1.0 - 1e-7 || cos_gamma_raw > 1.0 + 1e-7) {
    return solutions;  // Target out of reach for this q7
  }
  const double cos_gamma = std::clamp(cos_gamma_raw, -1.0, 1.0);
  const double gamma = std::acos(cos_gamma);

  // Two possible elbow angles from Law of Cosines (Panda q4 is in [-3.0718, -0.0698])
  const std::array<double, 2> q4_candidates = {
      normalize_angle(gamma - kPi - phi_24 - phi_46),
      normalize_angle(-gamma - kPi - phi_24 - phi_46),
  };

  // Vector (p_2 - p_6) expressed in frame {6}
  const Eigen::Vector3d v_in_6 = R_0_6.transpose() * (p_2 - p_6);

  for (double q4 : q4_candidates) {
    if (filter_limits && (q4 < model.q_min[3] - 1e-6 || q4 > model.q_max[3] + 1e-6)) {
      continue;
    }

    // In frame {4}:
    // p_2 - p_4 = R_z(-q4) * [-a4, -d3, 0]^T
    // p_6 - p_4 = [a5, d5, 0]^T
    const double c4 = std::cos(q4);
    const double s4 = std::sin(q4);
    const double p24_4x = c4 * (-model.a4) + s4 * (-model.d3);
    const double p24_4y = -s4 * (-model.a4) + c4 * (-model.d3);
    const double p26_4x = p24_4x - model.a5;
    const double p26_4y = p24_4y - model.d5;

    // Solve v_x * sin(q6) + v_y * cos(q6) = p26_4y
    const double A = v_in_6.x();
    const double B = v_in_6.y();
    const double C = p26_4y;
    const double R_AB = std::hypot(A, B);

    if (R_AB < 1e-9) {
      continue;
    }
    const double ratio = C / R_AB;
    if (ratio < -1.0 - 1e-7 || ratio > 1.0 + 1e-7) {
      continue;
    }
    const double delta = std::acos(std::clamp(ratio, -1.0, 1.0));
    const double base_angle = std::atan2(B, A);
    // A*sin(q6) + B*cos(q6) = R_AB * sin(q6 + base_angle) = C
    const std::array<double, 2> q6_candidates = {
        normalize_angle(std::asin(std::clamp(ratio, -1.0, 1.0)) - base_angle),
        normalize_angle(kPi - std::asin(std::clamp(ratio, -1.0, 1.0)) - base_angle),
    };
    (void)delta;

    for (double q6 : q6_candidates) {
      // Handle Panda's positive-extended q6 range [ -0.0175, 3.7525 ]:
      // a wrapped angle in [-pi, -0.0175) could correspond to q6 + 2*pi <= 3.7525
      std::vector<double> q6_equiv = {q6};
      if (q6 < model.q_min[5] - 1e-6 && (q6 + 2.0 * kPi) <= model.q_max[5] + 1e-6) {
        q6_equiv.push_back(q6 + 2.0 * kPi);
      }

      for (double q6_val : q6_equiv) {
        if (filter_limits &&
            (q6_val < model.q_min[5] - 1e-6 || q6_val > model.q_max[5] + 1e-6)) {
          continue;
        }

        const auto& row6 = model.mdh_params[5];
        const Eigen::Matrix4d T_5_6 =
            modified_dh_transform(row6.a, row6.alpha, row6.d, q6_val + row6.theta_offset);
        const Eigen::Matrix3d R_0_5 = R_0_6 * T_5_6.block<3, 3>(0, 0).transpose();
        const Eigen::Vector3d u_in_5 = R_0_5.transpose() * (p_2 - p_6);

        // u_in_5.x = c5 * p26_4x, u_in_5.y = -s5 * p26_4x
        double q5 = 0.0;
        if (std::abs(p26_4x) > 1e-9) {
          q5 = std::atan2(-u_in_5.y() / p26_4x, u_in_5.x() / p26_4x);
        } else {
          continue;
        }
        q5 = normalize_angle(q5);
        if (filter_limits && (q5 < model.q_min[4] - 1e-6 || q5 > model.q_max[4] + 1e-6)) {
          continue;
        }

        // Compute R_3_7(q4, q5, q6, q7) -> R_0_3 = R_0_7 * R_3_7^T
        const auto& r4 = model.mdh_params[3];
        const auto& r5 = model.mdh_params[4];
        const Eigen::Matrix4d T_3_4 =
            modified_dh_transform(r4.a, r4.alpha, r4.d, q4 + r4.theta_offset);
        const Eigen::Matrix4d T_4_5 =
            modified_dh_transform(r5.a, r5.alpha, r5.d, q5 + r5.theta_offset);
        const Eigen::Matrix3d R_3_7 =
            T_3_4.block<3, 3>(0, 0) * T_4_5.block<3, 3>(0, 0) *
            T_5_6.block<3, 3>(0, 0) * T_6_7.block<3, 3>(0, 0);
        const Eigen::Matrix3d R_0_3 = R_0_7 * R_3_7.transpose();

        const double c2 = std::clamp(R_0_3(2, 2), -1.0, 1.0);
        const double s2_abs = std::sqrt(std::max(0.0, 1.0 - c2 * c2));

        if (s2_abs > 1e-7) {
          for (double sgn2 : {1.0, -1.0}) {
            const double s2 = sgn2 * s2_abs;
            const double q2 = std::atan2(s2, c2);
            const double q1 = normalize_angle(std::atan2(R_0_3(1, 2) / s2, R_0_3(0, 2) / s2));
            const double q3 = normalize_angle(std::atan2(R_0_3(2, 1) / s2, -R_0_3(2, 0) / s2));

            Vector7d q_cand;
            q_cand << q1, q2, q3, q4, q5, q6_val, q7_wrapped;

            if (filter_limits && !model.within_joint_limits(q_cand, 1e-5)) {
              continue;
            }
            // Verify against FK to reject spurious algebraic sign branches
            const Eigen::Matrix4d T_check = panda_fk_pose(q_cand, model, use_tcp, T_flange_tcp);
            const Vector6d err = pose_error_6d(T_check, T_target);
            if (err.head<3>().norm() < 1e-4 && err.tail<3>().norm() < 1e-3) {
              if (!is_duplicate_solution(solutions, q_cand)) {
                solutions.push_back(q_cand);
              }
            }
          }
        } else {
          // Gimbal lock: q2 ~ 0 or pi -> q1 + q3 determined
          const double q2 = (c2 >= 0.0) ? 0.0 : kPi;
          const double q1 = 0.0;
          const double q3 = normalize_angle(std::atan2(R_0_3(1, 0), R_0_3(0, 0)));
          Vector7d q_cand;
          q_cand << q1, q2, q3, q4, q5, q6_val, q7_wrapped;
          if ((!filter_limits || model.within_joint_limits(q_cand, 1e-5))) {
            const Eigen::Matrix4d T_check = panda_fk_pose(q_cand, model, use_tcp, T_flange_tcp);
            const Vector6d err = pose_error_6d(T_check, T_target);
            if (err.head<3>().norm() < 1e-4 && err.tail<3>().norm() < 1e-3) {
              if (!is_duplicate_solution(solutions, q_cand)) {
                solutions.push_back(q_cand);
              }
            }
          }
        }
      }
    }
  }

  return solutions;
}

IKResult PandaAnalyticalIK::solve_impl(const Eigen::Matrix4d& T_target,
                                       const Vector7d& q_init,
                                       const IKOptions& options) const {
  IKResult res;
  std::vector<Vector7d> all_candidates;

  // 1. Try user-specified q7 (or q_init[6] if q7_redundant is 0? Use options.q7_redundant if set,
  //    or try q_init[6] first, then options.q7_redundant, then a q7 sweep if needed).
  std::vector<double> q7_trials;
  q7_trials.push_back(options.q7_redundant);
  if (std::abs(options.q7_redundant - q_init[6]) > 1e-6) {
    q7_trials.push_back(q_init[6]);
  }

  for (double q7 : q7_trials) {
    auto sols = panda_analytical_ik_for_q7(
        T_target, q7, model_, options.use_tcp, options.T_flange_tcp, options.enforce_joint_limits);
    for (const auto& s : sols) {
      if (!is_duplicate_solution(all_candidates, s)) {
        all_candidates.push_back(s);
      }
    }
  }

  // 2. If no valid branch found for the initial q7, sweep q7 across [q_min[6], q_max[6]]
  if (all_candidates.empty() && options.sweep_q7_if_needed) {
    constexpr int kNumGrid = 36;
    const double q7_lo = model_.q_min[6] + 1e-3;
    const double q7_hi = model_.q_max[6] - 1e-3;
    for (int i = 0; i <= kNumGrid; ++i) {
      const double q7 = q7_lo + (q7_hi - q7_lo) * (static_cast<double>(i) / kNumGrid);
      auto sols = panda_analytical_ik_for_q7(
          T_target, q7, model_, options.use_tcp, options.T_flange_tcp, options.enforce_joint_limits);
      for (const auto& s : sols) {
        if (!is_duplicate_solution(all_candidates, s)) {
          all_candidates.push_back(s);
        }
      }
    }
  }

  if (all_candidates.empty()) {
    res.success = false;
    res.q = q_init;
    res.iterations = 1;
    res.message = "no_valid_analytical_branch";
    return res;
  }

  // 3. Candidate ranking: minimize weighted joint displacement + joint-limit proximity penalty
  const Vector7d q_mid = model_.q_mid();
  const Vector7d q_range = model_.q_range();
  auto score_candidate = [&](const Vector7d& q) -> double {
    const double disp = (q - q_init).squaredNorm();
    double limit_cost = 0.0;
    for (int i = 0; i < 7; ++i) {
      const double norm_dist = (q[i] - q_mid[i]) / (0.5 * q_range[i]);
      limit_cost += norm_dist * norm_dist;
    }
    return disp + 0.05 * limit_cost;
  };

  auto best_it = std::min_element(
      all_candidates.begin(), all_candidates.end(),
      [&](const Vector7d& a, const Vector7d& b) {
        return score_candidate(a) < score_candidate(b);
      });

  res.success = true;
  res.q = *best_it;
  res.iterations = 1;
  res.message = "converged";
  res.candidate_solutions = std::move(all_candidates);
  return res;
}

}  // namespace ik_core
