cmake_minimum_required(VERSION 3.23)
project(petal_negative_case LANGUAGES CXX)

# Standalone mini-project used by try_compile(): builds the single TU named
# by NEGATIVE_SRC against the petal headers. The parent build passes
# -DNEGATIVE_SRC=<case.cpp> -DPETAL_SOURCE_DIR=<repo root> via CMAKE_FLAGS.
# PETAL_SOURCE_DIR defaults to the repo root relative to this directory, so
# the project also configures standalone for manual checks.

if(NOT DEFINED NEGATIVE_SRC)
  message(FATAL_ERROR "petal_negative_case requires -DNEGATIVE_SRC=<case.cpp>")
endif()

if(NOT DEFINED PETAL_SOURCE_DIR)
  get_filename_component(PETAL_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../.."
    ABSOLUTE)
endif()

add_executable(negative_case "${NEGATIVE_SRC}")
target_include_directories(negative_case PRIVATE "${PETAL_SOURCE_DIR}/include")
target_compile_features(negative_case PRIVATE cxx_std_23)
set_target_properties(negative_case PROPERTIES CXX_EXTENSIONS OFF)
