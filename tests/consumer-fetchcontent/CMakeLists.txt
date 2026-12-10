cmake_minimum_required(VERSION 3.23)
project(petal_consumer_fetchcontent LANGUAGES CXX)

# Standalone consumer: pulls petal in with FetchContent using SOURCE_DIR
# pointing at this repository (no network, no install step).
# PETAL_REPO_DIR defaults to the repo root relative to this directory.

if(NOT DEFINED PETAL_REPO_DIR)
  get_filename_component(PETAL_REPO_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../.."
    ABSOLUTE)
endif()

include(FetchContent)
FetchContent_Declare(petal SOURCE_DIR "${PETAL_REPO_DIR}")
FetchContent_MakeAvailable(petal)

add_executable(petal_consumer_fetchcontent main.cpp)
target_link_libraries(petal_consumer_fetchcontent PRIVATE petal::petal)
target_compile_features(petal_consumer_fetchcontent PRIVATE cxx_std_23)
set_target_properties(petal_consumer_fetchcontent PROPERTIES CXX_EXTENSIONS OFF)
