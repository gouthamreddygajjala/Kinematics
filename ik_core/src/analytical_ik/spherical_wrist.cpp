#include "ik_core/analytical_ik.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace ik_core {

namespace {
constexpr double kHalfPi = 3.14159265358979323846 / 2.0;
constexpr double kPi = 3.14159265358979323846;

std::array<DHRow, 6> make_sw_dh(const SphericalWrist6DOFParams& p) {
  return {{
      {0.0, kHalfPi, p.d1, 0.0},
      {p.a2, 0.0, 0.0, 0.0},
      {p.a3, kHalfPi, 0.0, 0.0},
      {0.0, -kHalfPi, p.d4, 0.0},
      {0.0, kHalfPi, 0.0, 0.0},
      {0.0, 0.0, p.d6, 0.0},
  }};
}
}  // namespace

Eigen::Matrix4d spherical_wrist_6dof_fk(
    const Eigen::Matrix<double, 6, 1>& q,
    const SphericalWrist6DOFParams& params) {
  const auto dh = make_sw_dh(params);
  Eigen::Matrix4d T = Eigen::Matrix4d::Identity();
  for (int i = 0; i < 6; ++i) {
    T = T * standard_dh_transform(dh[i].a, dh[i].alpha, dh[i].d, q[i]);
  }
  return T;
}

std::vector<Eigen::Matrix<double, 6, 1>> solve_spherical_wrist_6dof(
    const Eigen::Matrix4d& T_target,
    const SphericalWrist6DOFParams& params,
    bool filter_limits) {
  std::vector<Eigen::Matrix<double, 6, 1>> solutions;
  const Eigen::Matrix3d R06 = T_target.block<3, 3>(0, 0);
  const Eigen::Vector3d p06 = T_target.block<3, 1>(0, 3);
  const Eigen::Vector3d z06 = R06.col(2);

  // 1. Wrist center p_w = p06 - d6 * z06
  const Eigen::Vector3d pw = p06 - params.d6 * z06;
  const double wx = pw.x();
  const double wy = pw.y();
  const double wz = pw.z();

  // Base azimuth q1: shoulder-front and shoulder-back
  const double r_xy = std::hypot(wx, wy);
  std::vector<double> q1_candidates;
  if (r_xy < 1e-9) {
    q1_candidates = {0.0};
  } else {
    const double q1_a = std::atan2(wy, wx);
    const double q1_b = normalize_angle(q1_a + kPi);
    q1_candidates = {q1_a, q1_b};
  }

  // Link 3-4 effective length: L3 = hypot(a3, d4), offset phi = atan2(d4, a3)
  const double L2 = params.a2;
  const double L3 = std::hypot(params.a3, params.d4);
  const double phi = std::atan2(params.d4, params.a3);

  const auto dh = make_sw_dh(params);

  for (double q1 : q1_candidates) {
    // Wrist center in frame rotated by q1 around Z:
    const double r = std::cos(q1) * wx + std::sin(q1) * wy;
    const double s = wz - params.d1;
    const double D_sq = r * r + s * s;
    const double cos_alpha = (D_sq - L2 * L2 - L3 * L3) / (2.0 * L2 * L3);

    if (cos_alpha < -1.0 - 1e-9 || cos_alpha > 1.0 + 1e-9) {
      continue;  // Unreachable for this q1 branch
    }
    const double cos_c = std::clamp(cos_alpha, -1.0, 1.0);
    const double sin_c = std::sqrt(std::max(0.0, 1.0 - cos_c * cos_c));

    // Two elbow branches: +sin_c and -sin_c
    for (double sgn_elbow : {1.0, -1.0}) {
      const double alpha = std::atan2(sgn_elbow * sin_c, cos_c);
      // In our SDH: p_w in {2} is [a3*c3 + d4*s3, a3*s3 - d4*c3, 0]
      // = L3 * [cos(q3 - phi), sin(q3 - phi), 0] with phi = atan2(d4, a3), so alpha = q3 - phi
      const double q3 = normalize_angle(alpha + phi);

      const double k1 = L2 + L3 * std::cos(alpha);
      const double k2 = L3 * std::sin(alpha);
      const double q2 = normalize_angle(std::atan2(s, r) - std::atan2(k2, k1));

      // Compute R03
      Eigen::Matrix4d T03 = Eigen::Matrix4d::Identity();
      T03 = T03 * standard_dh_transform(dh[0].a, dh[0].alpha, dh[0].d, q1);
      T03 = T03 * standard_dh_transform(dh[1].a, dh[1].alpha, dh[1].d, q2);
      T03 = T03 * standard_dh_transform(dh[2].a, dh[2].alpha, dh[2].d, q3);
      const Eigen::Matrix3d R03 = T03.block<3, 3>(0, 0);
      const Eigen::Matrix3d R36 = R03.transpose() * R06;

      // Spherical wrist Z(-Y)Z decomposition:
      // T4(q4) * T5(q5) * T6(q6) with alpha4=-pi/2, alpha5=pi/2, alpha6=0:
      // R36(2,2) = cos(q5)
      const double c5 = std::clamp(R36(2, 2), -1.0, 1.0);
      const double s5 = std::sqrt(std::max(0.0, 1.0 - c5 * c5));

      if (s5 > 1e-7) {
        for (double sgn_wrist : {1.0, -1.0}) {
          const double q5 = std::atan2(sgn_wrist * s5, c5);
          // From R4*R5*R6:
          // R36(0,2) = -c4*s5 (wait: with alpha4=-pi/2, R4 = Rz(q4)Rx(-pi/2), R5 = Rz(q5)Rx(pi/2)):
          // Let's verify: R4*R5 col 2 = [c4*s5, s4*s5, c5]?
          // Rz(q4)*Rx(-pi/2) = [[c4,0,-s4],[s4,0,c4],[0,-1,0]]
          // Rz(q5)*Rx(pi/2)  = [[c5,0,s5],[s5,0,-c5],[0,1,0]]
          // Product col 2 = [c4*s5 + (-s4)*(0)... wait: c4*s5, s4*s5, -(-c5)?]
          // Row 0 of R4 * col 2 of R5 = c4*s5 + 0*(-c5) + (-s4)*(0) = c4*s5!
          // Row 1 of R4 * col 2 of R5 = s4*s5!
          // Row 2 of R4 * col 2 of R5 = 0*s5 + (-1)*(-c5) + 0 = c5!
          // Row 2 of R4*R5 = [-s5, 0, c5] -> * R6:
          // R36(2,0) = -s5*c6, R36(2,1) = s5*s6
          const double q4 = normalize_angle(std::atan2(sgn_wrist * R36(1, 2), sgn_wrist * R36(0, 2)));
          const double q6 = normalize_angle(std::atan2(sgn_wrist * R36(2, 1), -sgn_wrist * R36(2, 0)));

          Eigen::Matrix<double, 6, 1> q_sol;
          q_sol << q1, q2, q3, q4, q5, q6;
          if (!filter_limits ||
              ((q_sol.array() >= params.q_min.array() - 1e-6).all() &&
               (q_sol.array() <= params.q_max.array() + 1e-6).all())) {
            solutions.push_back(q_sol);
          }
        }
      } else {
        // Wrist singularity (q5 == 0 or pi): q4 + q6 (or q4 - q6) is determined
        const double q5 = (c5 >= 0.0) ? 0.0 : kPi;
        const double q4 = 0.0;
        const double q6 = normalize_angle(std::atan2(R36(1, 0), R36(0, 0)));
        Eigen::Matrix<double, 6, 1> q_sol;
        q_sol << q1, q2, q3, q4, q5, q6;
        if (!filter_limits ||
            ((q_sol.array() >= params.q_min.array() - 1e-6).all() &&
             (q_sol.array() <= params.q_max.array() + 1e-6).all())) {
          solutions.push_back(q_sol);
        }
      }
    }
  }

  return solutions;
}

}  // namespace ik_core
