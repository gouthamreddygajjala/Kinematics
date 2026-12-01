#pragma once

#include <memory>
#include <string>
#include <vector>

#include "ik_core/robot_model.hpp"
#include "ik_core/solver_interface.hpp"

namespace ik_core {

/// Return list of all registered IK solver identifiers.
std::vector<std::string> available_solvers();

/// Create an IK solver by name (raises std::invalid_argument if unknown).
std::shared_ptr<IKSolver> create_solver(
    const std::string& solver_name,
    const PandaModel& model = default_panda_model());

}  // namespace ik_core
