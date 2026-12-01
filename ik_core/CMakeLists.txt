cmake_minimum_required(VERSION 3.16)
project(ik_core LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Eigen3 3.3 REQUIRED NO_MODULE)
find_package(pybind11 REQUIRED)
find_package(nlohmann_json REQUIRED)

add_library(ik_core STATIC
  src/transforms.cpp
  src/robot_model.cpp
  src/forward_kinematics.cpp
  src/jacobian.cpp
  src/analytical_ik/spherical_wrist.cpp
  src/analytical_ik/panda_ik.cpp
  src/numerical_ik/numerical_ik_base.cpp
  src/numerical_ik/jacobian_transpose.cpp
  src/numerical_ik/pseudoinverse.cpp
  src/numerical_ik/dls.cpp
  src/numerical_ik/adaptive_dls.cpp
  src/numerical_ik/newton_raphson.cpp
  src/numerical_ik/levenberg_marquardt.cpp
  src/numerical_ik/null_space.cpp
  src/solver_factory.cpp
  src/benchmark.cpp
)
target_include_directories(ik_core PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_link_libraries(ik_core PUBLIC Eigen3::Eigen)
target_compile_options(ik_core PRIVATE -O3 -Wall -Wextra)

pybind11_add_module(ik_core_cpp
  bindings/pybind_module.cpp
)
target_link_libraries(ik_core_cpp PRIVATE ik_core)
set_target_properties(ik_core_cpp PROPERTIES
  LIBRARY_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/../build"
)

add_executable(ik_worker
  worker/ik_worker.cpp
)
target_link_libraries(ik_worker PRIVATE ik_core zmq nlohmann_json::nlohmann_json)
target_compile_options(ik_worker PRIVATE -O3 -Wall -Wextra)
set_target_properties(ik_worker PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/../build"
)
