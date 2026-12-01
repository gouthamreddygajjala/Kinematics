#include "ik_core/benchmark.hpp"

#include <algorithm>
#include <numeric>
#include <random>

#include "ik_core/forward_kinematics.hpp"
#include "ik_core/solver_factory.hpp"

namespace ik_core {

namespace {
double percentile(std::vector<double> sorted_vals, double p) {
  if (sorted_vals.empty()) {
    return 0.0;
  }
  std::sort(sorted_vals.begin(), sorted_vals.end());
  const double idx = p * static_cast<double>(sorted_vals.size() - 1);
  const size_t lo = static_cast<size_t>(idx);
  const size_t hi = std::min(lo + 1, sorted_vals.size() - 1);
  const double frac = idx - static_cast<double>(lo);
  return sorted_vals[lo] * (1.0 - frac) + sorted_vals[hi] * frac;
}
}  // namespace

std::vector<BenchmarkTask> generate_panda_benchmark_tasks(
    int num_tasks,
    unsigned int seed,
    const PandaModel& model,
    bool use_tcp) {
  std::mt19937 rng(seed);
  std::vector<BenchmarkTask> tasks;
  tasks.reserve(num_tasks);

  for (int i = 0; i < num_tasks; ++i) {
    Vector7d q_goal;
    Vector7d q_init;
    for (int j = 0; j < 7; ++j) {
      std::uniform_real_distribution<double> dist(model.q_min[j] + 0.05,
                                                  model.q_max[j] - 0.05);
      q_goal[j] = dist(rng);
      // Perturb around q_goal or use a mix of near-home & random initializations
      if (i % 2 == 0) {
        std::normal_distribution<double> perturb(0.0, 0.35);
        q_init[j] = std::clamp(q_goal[j] + perturb(rng), model.q_min[j], model.q_max[j]);
      } else {
        q_init[j] = model.q_home[j];
      }
    }
    BenchmarkTask t;
    t.T_target = panda_fk_pose(q_goal, model, use_tcp);
    t.q_init = q_init;
    tasks.push_back(t);
  }
  return tasks;
}

std::vector<SolverBenchmarkStats> run_ik_benchmark(
    const std::vector<BenchmarkTask>& tasks,
    const std::vector<std::string>& solver_names,
    const IKOptions& options,
    const PandaModel& model) {
  const std::vector<std::string> names =
      solver_names.empty() ? available_solvers() : solver_names;

  std::vector<SolverBenchmarkStats> results;
  results.reserve(names.size());

  for (const auto& name : names) {
    auto solver = create_solver(name, model);
    SolverBenchmarkStats stats;
    stats.solver_name = name;
    stats.num_trials = static_cast<int>(tasks.size());

    if (tasks.empty()) {
      results.push_back(stats);
      continue;
    }

    std::vector<double> times_ms;
    times_ms.reserve(tasks.size());
    double sum_iter = 0.0;
    double sum_pos = 0.0;
    double sum_rot = 0.0;
    double sum_disp = 0.0;
    double sum_manip = 0.0;

    for (const auto& task : tasks) {
      const IKResult res = solver->solve(task.T_target, task.q_init, options);
      times_ms.push_back(res.computation_time_ms);
      if (res.success) {
        stats.num_successes++;
      }
      if (!res.within_limits) {
        stats.joint_limit_violations++;
      }
      sum_iter += static_cast<double>(res.iterations);
      sum_pos += res.pos_error;
      sum_rot += res.rot_error;
      sum_disp += res.joint_displacement;
      sum_manip += res.manipulability;
    }

    const double n = static_cast<double>(tasks.size());
    stats.success_rate = static_cast<double>(stats.num_successes) / n;
    stats.mean_time_ms = std::accumulate(times_ms.begin(), times_ms.end(), 0.0) / n;
    stats.median_time_ms = percentile(times_ms, 0.50);
    stats.p95_time_ms = percentile(times_ms, 0.95);
    stats.mean_iterations = sum_iter / n;
    stats.mean_pos_error = sum_pos / n;
    stats.mean_rot_error = sum_rot / n;
    stats.mean_joint_displacement = sum_disp / n;
    stats.mean_manipulability = sum_manip / n;

    results.push_back(stats);
  }

  return results;
}

}  // namespace ik_core
