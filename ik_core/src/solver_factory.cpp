#include "ik_core/solver_factory.hpp"

#include <stdexcept>

#include "ik_core/analytical_ik.hpp"
#include "ik_core/numerical_ik.hpp"

namespace ik_core {

std::vector<std::string> available_solvers() {
  return {
      "analytical_panda",
      "jacobian_transpose",
      "pseudoinverse",
      "dls",
      "adaptive_dls",
      "newton_raphson",
      "levenberg_marquardt",
      "null_space",
  };
}

std::shared_ptr<IKSolver> create_solver(const std::string& solver_name,
                                        const PandaModel& model) {
  if (solver_name == "analytical_panda") {
    return std::make_shared<PandaAnalyticalIK>(model);
  }
  if (solver_name == "jacobian_transpose") {
    return std::make_shared<JacobianTransposeIK>(model);
  }
  if (solver_name == "pseudoinverse") {
    return std::make_shared<PseudoinverseIK>(model);
  }
  if (solver_name == "dls") {
    return std::make_shared<DampedLeastSquaresIK>(model);
  }
  if (solver_name == "adaptive_dls") {
    return std::make_shared<AdaptiveDampedLeastSquaresIK>(model);
  }
  if (solver_name == "newton_raphson") {
    return std::make_shared<NewtonRaphsonIK>(model);
  }
  if (solver_name == "levenberg_marquardt") {
    return std::make_shared<LevenbergMarquardtIK>(model);
  }
  if (solver_name == "null_space") {
    return std::make_shared<NullSpaceIK>(model);
  }
  throw std::invalid_argument("Unknown IK solver name: " + solver_name);
}

}  // namespace ik_core
