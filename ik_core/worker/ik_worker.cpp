#include <zmq.h>

#include <atomic>
#include <csignal>
#include <cstring>
#include <iostream>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

#include "ik_core/benchmark.hpp"
#include "ik_core/robot_model.hpp"
#include "ik_core/solver_factory.hpp"
#include "ik_core/transforms.hpp"

using json = nlohmann::json;

namespace {
std::atomic<bool> g_running{true};

void handle_signal(int /*sig*/) {
  g_running = false;
}

Eigen::Matrix4d parse_target_pose(const json& target) {
  const auto& pos_j = target.at("position");
  Eigen::Vector3d pos(pos_j.at(0).get<double>(),
                      pos_j.at(1).get<double>(),
                      pos_j.at(2).get<double>());

  Eigen::Matrix3d R = Eigen::Matrix3d::Identity();
  if (target.contains("quat_xyzw")) {
    const auto& q_j = target.at("quat_xyzw");
    Eigen::Vector4d q(q_j.at(0).get<double>(), q_j.at(1).get<double>(),
                      q_j.at(2).get<double>(), q_j.at(3).get<double>());
    R = ik_core::quat_to_matrix(q);
  } else if (target.contains("rpy")) {
    const auto& r_j = target.at("rpy");
    R = ik_core::rpy_to_matrix(r_j.at(0).get<double>(),
                               r_j.at(1).get<double>(),
                               r_j.at(2).get<double>());
  } else {
    throw std::invalid_argument("Target must contain 'quat_xyzw' or 'rpy'.");
  }
  return ik_core::make_transform(R, pos);
}

json handle_request(const json& req) {
  const std::string cmd = req.value("cmd", "solve");

  if (cmd == "ping") {
    return json{{"ok", true}, {"solvers", ik_core::available_solvers()}};
  }

  if (cmd == "solve") {
    const std::string solver_name = req.at("solver").get<std::string>();
    const Eigen::Matrix4d T_target = parse_target_pose(req.at("target"));

    ik_core::Vector7d q_init = ik_core::default_panda_model().q_home;
    if (req.contains("q_init")) {
      const auto& qj = req.at("q_init");
      for (int i = 0; i < 7; ++i) {
        q_init[i] = qj.at(i).get<double>();
      }
    }

    ik_core::IKOptions opts;
    opts.use_tcp = req.value("use_tcp", true);
    opts.max_iterations = req.value("max_iterations", 200);
    opts.pos_tol = req.value("pos_tol", 1e-4);
    opts.rot_tol = req.value("rot_tol", 1e-3);
    opts.q7_redundant = req.value("q7_redundant", q_init[6]);
    opts.sweep_q7_if_needed = req.value("sweep_q7_if_needed", true);
    opts.enforce_joint_limits = req.value("enforce_joint_limits", true);

    auto solver = ik_core::create_solver(solver_name);
    const ik_core::IKResult res = solver->solve(T_target, q_init, opts);

    std::vector<double> q_vec(res.q.data(), res.q.data() + 7);
    return json{
        {"ok", true},
        {"success", res.success},
        {"q", q_vec},
        {"computation_time_ms", res.computation_time_ms},
        {"iterations", res.iterations},
        {"pos_error", res.pos_error},
        {"rot_error", res.rot_error},
        {"within_limits", res.within_limits},
        {"manipulability", res.manipulability},
        {"joint_displacement", res.joint_displacement},
        {"solver_name", res.solver_name},
        {"message", res.message},
    };
  }

  if (cmd == "benchmark") {
    const int num_tasks = req.value("num_tasks", 30);
    const unsigned int seed = req.value("seed", 42u);
    const bool use_tcp = req.value("use_tcp", true);
    std::vector<std::string> solvers;
    if (req.contains("solvers") && req.at("solvers").is_array()) {
      solvers = req.at("solvers").get<std::vector<std::string>>();
    }

    ik_core::IKOptions opts;
    opts.use_tcp = use_tcp;
    opts.max_iterations = req.value("max_iterations", 250);

    const auto tasks = ik_core::generate_panda_benchmark_tasks(
        num_tasks, seed, ik_core::default_panda_model(), use_tcp);
    const auto stats = ik_core::run_ik_benchmark(tasks, solvers, opts);

    json arr = json::array();
    for (const auto& s : stats) {
      arr.push_back(json{
          {"solver_name", s.solver_name},
          {"num_trials", s.num_trials},
          {"num_successes", s.num_successes},
          {"success_rate", s.success_rate},
          {"mean_time_ms", s.mean_time_ms},
          {"median_time_ms", s.median_time_ms},
          {"p95_time_ms", s.p95_time_ms},
          {"mean_iterations", s.mean_iterations},
          {"mean_pos_error", s.mean_pos_error},
          {"mean_rot_error", s.mean_rot_error},
          {"mean_joint_displacement", s.mean_joint_displacement},
          {"mean_manipulability", s.mean_manipulability},
          {"joint_limit_violations", s.joint_limit_violations},
      });
    }
    return json{{"ok", true}, {"num_tasks", num_tasks}, {"results", arr}};
  }

  return json{{"ok", false}, {"error", "Unknown command: " + cmd}};
}
}  // namespace

int main(int argc, char** argv) {
  std::string endpoint = "tcp://127.0.0.1:5555";
  for (int i = 1; i + 1 < argc; ++i) {
    if (std::string(argv[i]) == "--endpoint") {
      endpoint = argv[i + 1];
    }
  }

  std::signal(SIGINT, handle_signal);
  std::signal(SIGTERM, handle_signal);

  void* ctx = zmq_ctx_new();
  void* rep = zmq_socket(ctx, ZMQ_REP);
  int rcv_timeout_ms = 250;
  zmq_setsockopt(rep, ZMQ_RCVTIMEO, &rcv_timeout_ms, sizeof(rcv_timeout_ms));

  if (zmq_bind(rep, endpoint.c_str()) != 0) {
    std::cerr << "[ik_worker] Failed to bind ZeroMQ REP socket on " << endpoint
              << ": " << zmq_strerror(zmq_errno()) << std::endl;
    zmq_close(rep);
    zmq_ctx_destroy(ctx);
    return 1;
  }

  std::cout << "[ik_worker] C++ IK Worker listening on " << endpoint << std::endl;

  while (g_running) {
    zmq_msg_t msg;
    zmq_msg_init(&msg);
    const int rc = zmq_msg_recv(&msg, rep, 0);
    if (rc < 0) {
      zmq_msg_close(&msg);
      if (zmq_errno() == EAGAIN || zmq_errno() == EINTR) {
        continue;
      }
      break;
    }

    std::string payload(static_cast<const char*>(zmq_msg_data(&msg)),
                        zmq_msg_size(&msg));
    zmq_msg_close(&msg);

    std::string reply_str;
    try {
      const json req = json::parse(payload);
      reply_str = handle_request(req).dump();
    } catch (const std::exception& e) {
      reply_str = json{{"ok", false}, {"error", e.what()}}.dump();
    }

    zmq_send(rep, reply_str.data(), reply_str.size(), 0);
  }

  zmq_close(rep);
  zmq_ctx_destroy(ctx);
  std::cout << "[ik_worker] Shutdown complete." << std::endl;
  return 0;
}
