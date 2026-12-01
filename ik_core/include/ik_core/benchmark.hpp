#pragma once

#include <string>
#include <vector>
#include <Eigen/Dense>

#include "ik_core/robot_model.hpp"
#include "ik_core/solver_interface.hpp"
#include "ik_core/transforms.hpp"

namespace ik_core {

struct BenchmarkTask {
  Eigen::Matrix4d T_target;
  Vector7d q_init;
};

struct SolverBenchmarkStats {
  std::string solver_name;
  int num_trials = 0;
  int num_successes = 0;
  double success_rate = 0.0;
  double mean_time_ms = 0.0;
  double median_time_ms = 0.0;
  double p95_time_ms = 0.0;
  double mean_iterations = 0.0;
  double mean_pos_error = 0.0;
  double mean_rot_error = 0.0;
  double mean_joint_displacement = 0.0;
  double mean_manipulability = 0.0;
  int joint_limit_violations = 0;
};

/// Generate `num_tasks` deterministic reachable benchmark tasks (T_target, q_init).
std::vector<BenchmarkTask> generate_panda_benchmark_tasks(
    int num_tasks,
    unsigned int seed = 42,
    const PandaModel& model = default_panda_model(),
    bool use_tcp = false);

/// Run all specified solvers (or all registered solvers if empty) on identical tasks.
std::vector<SolverBenchmarkStats> run_ik_benchmark(
    const std::vector<BenchmarkTask>& tasks,
    const std::vector<std::string>& solver_names = {},
    const IKOptions& options = IKOptions{},
    const PandaModel& model = default_panda_model());

}  // namespace ik_core
