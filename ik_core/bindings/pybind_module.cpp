#include <pybind11/eigen.h>
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

#include "ik_core/analytical_ik.hpp"
#include "ik_core/benchmark.hpp"
#include "ik_core/forward_kinematics.hpp"
#include "ik_core/jacobian.hpp"
#include "ik_core/numerical_ik.hpp"
#include "ik_core/robot_model.hpp"
#include "ik_core/solver_factory.hpp"
#include "ik_core/solver_interface.hpp"
#include "ik_core/transforms.hpp"

namespace py = pybind11;

PYBIND11_MODULE(ik_core_cpp, m) {
  m.doc() = "C++17 Franka Panda kinematics, inverse kinematics, and benchmarking core";

  // Transforms
  m.def("normalize_angle", &ik_core::normalize_angle);
  m.def("normalize_angles", &ik_core::normalize_angles);
  m.def("skew", &ik_core::skew);
  m.def("rot_x", &ik_core::rot_x);
  m.def("rot_y", &ik_core::rot_y);
  m.def("rot_z", &ik_core::rot_z);
  m.def("make_transform", &ik_core::make_transform);
  m.def("invert_transform", &ik_core::invert_transform);
  m.def("rpy_to_matrix", &ik_core::rpy_to_matrix);
  m.def("matrix_to_rpy", &ik_core::matrix_to_rpy);
  m.def("quat_to_matrix", &ik_core::quat_to_matrix);
  m.def("matrix_to_quat", &ik_core::matrix_to_quat);
  m.def("rotation_error_axis_angle", &ik_core::rotation_error_axis_angle);
  m.def("pose_error_6d", &ik_core::pose_error_6d);
  m.def("standard_dh_transform", &ik_core::standard_dh_transform);
  m.def("modified_dh_transform", &ik_core::modified_dh_transform);
  m.def("is_valid_transform", &ik_core::is_valid_transform, py::arg("T"), py::arg("tol") = 1e-6);

  // Robot model
  py::class_<ik_core::DHRow>(m, "DHRow")
      .def(py::init<double, double, double, double>(),
           py::arg("a"), py::arg("alpha"), py::arg("d"), py::arg("theta_offset") = 0.0)
      .def_readwrite("a", &ik_core::DHRow::a)
      .def_readwrite("alpha", &ik_core::DHRow::alpha)
      .def_readwrite("d", &ik_core::DHRow::d)
      .def_readwrite("theta_offset", &ik_core::DHRow::theta_offset);

  py::class_<ik_core::PandaModel>(m, "PandaModel")
      .def(py::init<>())
      .def_readonly_static("num_joints", &ik_core::PandaModel::kNumJoints)
      .def_readonly("d1", &ik_core::PandaModel::d1)
      .def_readonly("d3", &ik_core::PandaModel::d3)
      .def_readonly("a4", &ik_core::PandaModel::a4)
      .def_readonly("d5", &ik_core::PandaModel::d5)
      .def_readonly("a5", &ik_core::PandaModel::a5)
      .def_readonly("a7", &ik_core::PandaModel::a7)
      .def_readonly("d_flange", &ik_core::PandaModel::d_flange)
      .def_readonly("mdh_params", &ik_core::PandaModel::mdh_params)
      .def_readonly("q_min", &ik_core::PandaModel::q_min)
      .def_readonly("q_max", &ik_core::PandaModel::q_max)
      .def_readonly("qd_max", &ik_core::PandaModel::qd_max)
      .def_readonly("qdd_max", &ik_core::PandaModel::qdd_max)
      .def_readonly("q_home", &ik_core::PandaModel::q_home)
      .def("q_mid", &ik_core::PandaModel::q_mid)
      .def("q_range", &ik_core::PandaModel::q_range)
      .def("T_flange_from_joint7", &ik_core::PandaModel::T_flange_from_joint7)
      .def("T_hand_from_flange", &ik_core::PandaModel::T_hand_from_flange)
      .def("T_tcp_from_flange", &ik_core::PandaModel::T_tcp_from_flange, py::arg("tcp_offset_z") = -1.0)
      .def("within_joint_limits", &ik_core::PandaModel::within_joint_limits, py::arg("q"), py::arg("tol") = 1e-6)
      .def("joint_limit_violation", &ik_core::PandaModel::joint_limit_violation)
      .def("clamp_joints", &ik_core::PandaModel::clamp_joints);

  m.def("default_panda_model", &ik_core::default_panda_model, py::return_value_policy::reference);

  // Forward kinematics
  py::class_<ik_core::FKResult>(m, "FKResult")
      .def_readonly("T_0_links", &ik_core::FKResult::T_0_links)
      .def_readonly("T_flange", &ik_core::FKResult::T_flange)
      .def_readonly("T_tcp", &ik_core::FKResult::T_tcp)
      .def_readonly("T_ee", &ik_core::FKResult::T_ee)
      .def_readonly("joint_origins", &ik_core::FKResult::joint_origins)
      .def_readonly("joint_axes", &ik_core::FKResult::joint_axes);

  m.def("forward_kinematics_standard_dh", &ik_core::forward_kinematics_standard_dh,
        py::arg("dh_table"), py::arg("q"), py::arg("T_base") = std::nullopt, py::arg("T_tool") = std::nullopt);
  m.def("forward_kinematics_modified_dh", &ik_core::forward_kinematics_modified_dh,
        py::arg("mdh_table"), py::arg("q"), py::arg("T_base") = std::nullopt, py::arg("T_tool") = std::nullopt);
  m.def("panda_fk", &ik_core::panda_fk,
        py::arg("q"), py::arg("model") = ik_core::default_panda_model(),
        py::arg("use_tcp") = false, py::arg("T_flange_tcp") = std::nullopt);
  m.def("panda_fk_pose", &ik_core::panda_fk_pose,
        py::arg("q"), py::arg("model") = ik_core::default_panda_model(),
        py::arg("use_tcp") = false, py::arg("T_flange_tcp") = std::nullopt);
  m.def("panda_urdf_fk_reference", &ik_core::panda_urdf_fk_reference,
        py::arg("q"), py::arg("model") = ik_core::default_panda_model());

  // Jacobian
  m.def("panda_jacobian", &ik_core::panda_jacobian,
        py::arg("q"), py::arg("model") = ik_core::default_panda_model(),
        py::arg("use_tcp") = false, py::arg("T_flange_tcp") = std::nullopt);
  m.def("jacobian_from_fk", &ik_core::jacobian_from_fk);
  m.def("panda_numerical_jacobian", &ik_core::panda_numerical_jacobian,
        py::arg("q"), py::arg("model") = ik_core::default_panda_model(),
        py::arg("use_tcp") = false, py::arg("T_flange_tcp") = std::nullopt, py::arg("eps") = 1e-7);
  m.def("yoshikawa_manipulability", &ik_core::yoshikawa_manipulability);
  m.def("jacobian_min_singular_value", &ik_core::jacobian_min_singular_value);
  m.def("jacobian_condition_number", &ik_core::jacobian_condition_number);

  // Solver interface
  py::class_<ik_core::IKOptions>(m, "IKOptions")
      .def(py::init<>())
      .def_readwrite("max_iterations", &ik_core::IKOptions::max_iterations)
      .def_readwrite("pos_tol", &ik_core::IKOptions::pos_tol)
      .def_readwrite("rot_tol", &ik_core::IKOptions::rot_tol)
      .def_readwrite("use_tcp", &ik_core::IKOptions::use_tcp)
      .def_readwrite("T_flange_tcp", &ik_core::IKOptions::T_flange_tcp)
      .def_readwrite("q7_redundant", &ik_core::IKOptions::q7_redundant)
      .def_readwrite("sweep_q7_if_needed", &ik_core::IKOptions::sweep_q7_if_needed)
      .def_readwrite("enforce_joint_limits", &ik_core::IKOptions::enforce_joint_limits);

  py::class_<ik_core::IKResult>(m, "IKResult")
      .def(py::init<>())
      .def_readonly("success", &ik_core::IKResult::success)
      .def_readonly("q", &ik_core::IKResult::q)
      .def_readonly("computation_time_ms", &ik_core::IKResult::computation_time_ms)
      .def_readonly("iterations", &ik_core::IKResult::iterations)
      .def_readonly("pos_error", &ik_core::IKResult::pos_error)
      .def_readonly("rot_error", &ik_core::IKResult::rot_error)
      .def_readonly("within_limits", &ik_core::IKResult::within_limits)
      .def_readonly("manipulability", &ik_core::IKResult::manipulability)
      .def_readonly("joint_displacement", &ik_core::IKResult::joint_displacement)
      .def_readonly("solver_name", &ik_core::IKResult::solver_name)
      .def_readonly("message", &ik_core::IKResult::message)
      .def_readonly("candidate_solutions", &ik_core::IKResult::candidate_solutions);

  py::class_<ik_core::IKSolver, std::shared_ptr<ik_core::IKSolver>>(m, "IKSolver")
      .def("name", &ik_core::IKSolver::name)
      .def("solve", &ik_core::IKSolver::solve,
           py::arg("T_target"), py::arg("q_init"), py::arg("options") = ik_core::IKOptions{});

  // Analytical IK
  py::class_<ik_core::SphericalWrist6DOFParams>(m, "SphericalWrist6DOFParams")
      .def(py::init<>())
      .def_readwrite("d1", &ik_core::SphericalWrist6DOFParams::d1)
      .def_readwrite("a2", &ik_core::SphericalWrist6DOFParams::a2)
      .def_readwrite("a3", &ik_core::SphericalWrist6DOFParams::a3)
      .def_readwrite("d4", &ik_core::SphericalWrist6DOFParams::d4)
      .def_readwrite("d6", &ik_core::SphericalWrist6DOFParams::d6);

  m.def("spherical_wrist_6dof_fk", &ik_core::spherical_wrist_6dof_fk,
        py::arg("q"), py::arg("params") = ik_core::SphericalWrist6DOFParams{});
  m.def("solve_spherical_wrist_6dof", &ik_core::solve_spherical_wrist_6dof,
        py::arg("T_target"), py::arg("params") = ik_core::SphericalWrist6DOFParams{},
        py::arg("filter_limits") = true);
  m.def("panda_analytical_ik_for_q7", &ik_core::panda_analytical_ik_for_q7,
        py::arg("T_target"), py::arg("q7"),
        py::arg("model") = ik_core::default_panda_model(),
        py::arg("use_tcp") = false, py::arg("T_flange_tcp") = std::nullopt,
        py::arg("filter_limits") = true);

  py::class_<ik_core::PandaAnalyticalIK, ik_core::IKSolver,
             std::shared_ptr<ik_core::PandaAnalyticalIK>>(m, "PandaAnalyticalIK")
      .def(py::init<const ik_core::PandaModel&>(),
           py::arg("model") = ik_core::default_panda_model());

  // Numerical IK solvers
  py::class_<ik_core::JacobianTransposeIK, ik_core::IKSolver,
             std::shared_ptr<ik_core::JacobianTransposeIK>>(m, "JacobianTransposeIK")
      .def(py::init<const ik_core::PandaModel&, double>(),
           py::arg("model") = ik_core::default_panda_model(), py::arg("max_alpha") = 0.5);

  py::class_<ik_core::PseudoinverseIK, ik_core::IKSolver,
             std::shared_ptr<ik_core::PseudoinverseIK>>(m, "PseudoinverseIK")
      .def(py::init<const ik_core::PandaModel&, double>(),
           py::arg("model") = ik_core::default_panda_model(), py::arg("svd_tol") = 1e-4);

  py::class_<ik_core::DampedLeastSquaresIK, ik_core::IKSolver,
             std::shared_ptr<ik_core::DampedLeastSquaresIK>>(m, "DampedLeastSquaresIK")
      .def(py::init<const ik_core::PandaModel&, double>(),
           py::arg("model") = ik_core::default_panda_model(), py::arg("lambda") = 0.05);

  py::class_<ik_core::AdaptiveDampedLeastSquaresIK, ik_core::IKSolver,
             std::shared_ptr<ik_core::AdaptiveDampedLeastSquaresIK>>(m, "AdaptiveDampedLeastSquaresIK")
      .def(py::init<const ik_core::PandaModel&, double, double>(),
           py::arg("model") = ik_core::default_panda_model(),
           py::arg("lambda_max") = 0.15, py::arg("sigma_thresh") = 0.05);

  py::class_<ik_core::NewtonRaphsonIK, ik_core::IKSolver,
             std::shared_ptr<ik_core::NewtonRaphsonIK>>(m, "NewtonRaphsonIK")
      .def(py::init<const ik_core::PandaModel&, double>(),
           py::arg("model") = ik_core::default_panda_model(), py::arg("reg") = 1e-6);

  py::class_<ik_core::LevenbergMarquardtIK, ik_core::IKSolver,
             std::shared_ptr<ik_core::LevenbergMarquardtIK>>(m, "LevenbergMarquardtIK")
      .def(py::init<const ik_core::PandaModel&, double>(),
           py::arg("model") = ik_core::default_panda_model(), py::arg("lambda_init") = 1e-3);

  py::class_<ik_core::NullSpaceIK, ik_core::IKSolver,
             std::shared_ptr<ik_core::NullSpaceIK>>(m, "NullSpaceIK")
      .def(py::init<const ik_core::PandaModel&, double, double>(),
           py::arg("model") = ik_core::default_panda_model(),
           py::arg("lambda") = 0.02, py::arg("k_null") = 0.5);

  // Solver factory
  m.def("available_solvers", &ik_core::available_solvers);
  m.def("create_solver", &ik_core::create_solver,
        py::arg("solver_name"), py::arg("model") = ik_core::default_panda_model());

  // Benchmarking
  py::class_<ik_core::BenchmarkTask>(m, "BenchmarkTask")
      .def(py::init<>())
      .def_readwrite("T_target", &ik_core::BenchmarkTask::T_target)
      .def_readwrite("q_init", &ik_core::BenchmarkTask::q_init);

  py::class_<ik_core::SolverBenchmarkStats>(m, "SolverBenchmarkStats")
      .def(py::init<>())
      .def_readonly("solver_name", &ik_core::SolverBenchmarkStats::solver_name)
      .def_readonly("num_trials", &ik_core::SolverBenchmarkStats::num_trials)
      .def_readonly("num_successes", &ik_core::SolverBenchmarkStats::num_successes)
      .def_readonly("success_rate", &ik_core::SolverBenchmarkStats::success_rate)
      .def_readonly("mean_time_ms", &ik_core::SolverBenchmarkStats::mean_time_ms)
      .def_readonly("median_time_ms", &ik_core::SolverBenchmarkStats::median_time_ms)
      .def_readonly("p95_time_ms", &ik_core::SolverBenchmarkStats::p95_time_ms)
      .def_readonly("mean_iterations", &ik_core::SolverBenchmarkStats::mean_iterations)
      .def_readonly("mean_pos_error", &ik_core::SolverBenchmarkStats::mean_pos_error)
      .def_readonly("mean_rot_error", &ik_core::SolverBenchmarkStats::mean_rot_error)
      .def_readonly("mean_joint_displacement", &ik_core::SolverBenchmarkStats::mean_joint_displacement)
      .def_readonly("mean_manipulability", &ik_core::SolverBenchmarkStats::mean_manipulability)
      .def_readonly("joint_limit_violations", &ik_core::SolverBenchmarkStats::joint_limit_violations);

  m.def("generate_panda_benchmark_tasks", &ik_core::generate_panda_benchmark_tasks,
        py::arg("num_tasks"), py::arg("seed") = 42,
        py::arg("model") = ik_core::default_panda_model(), py::arg("use_tcp") = false);
  m.def("run_ik_benchmark", &ik_core::run_ik_benchmark,
        py::arg("tasks"), py::arg("solver_names") = std::vector<std::string>{},
        py::arg("options") = ik_core::IKOptions{},
        py::arg("model") = ik_core::default_panda_model());
}
