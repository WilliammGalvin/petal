cmake_minimum_required(VERSION 3.23)
project(petal_consumer_subdir LANGUAGES CXX)

# Standalone consumer: embeds petal with add_subdirectory() pointing at
# this repository (no network, no install step).
# PETAL_REPO_DIR defaults to the repo root relative to this directory.

if(NOT DEFINED PETAL_REPO_DIR)
  get_filename_component(PETAL_REPO_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../.."
    ABSOLUTE)
endif()

# The repo is out-of-tree relative to this project, so the binary
# directory must be given explicitly.
add_subdirectory("${PETAL_REPO_DIR}" petal-build)

add_executable(petal_consumer_subdir main.cpp)
target_link_libraries(petal_consumer_subdir PRIVATE petal::petal)
target_compile_features(petal_consumer_subdir PRIVATE cxx_std_23)
set_target_properties(petal_consumer_subdir PROPERTIES CXX_EXTENSIONS OFF)
