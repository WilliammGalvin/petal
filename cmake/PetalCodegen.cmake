include_guard(GLOBAL)

# Generates a C++ CLI header from an .orchard spec.
#
#   petal_add_cli(target SPEC cli/app.cli.orchard [OUTPUT app.cli.hpp]
#                 [NAMESPACE app])
#
# The generated header is added to the target and its directory is added to the
# target's include path. Requires the petal-gen executable: build petal with
# -DPETAL_BUILD_CODEGEN=ON, or install petal-gen and put it on PATH.
function(petal_add_cli target)
  cmake_parse_arguments(ARG "" "SPEC;OUTPUT;NAMESPACE" "" ${ARGN})

  if(NOT ARG_SPEC)
    message(FATAL_ERROR
      "petal_add_cli(${target}) requires SPEC <spec.cli.orchard>")
  endif()

  if(NOT TARGET ${target})
    message(FATAL_ERROR "petal_add_cli: target '${target}' does not exist")
  endif()

  get_filename_component(spec "${ARG_SPEC}" ABSOLUTE
    BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")

  if(ARG_OUTPUT)
    get_filename_component(output "${ARG_OUTPUT}" ABSOLUTE
      BASE_DIR "${CMAKE_CURRENT_BINARY_DIR}")
  else()
    get_filename_component(spec_name "${spec}" NAME)
    string(REGEX REPLACE "\\.[^.]*$" ".hpp" output_name "${spec_name}")
    set(output "${CMAKE_CURRENT_BINARY_DIR}/${output_name}")
  endif()

  get_filename_component(output_dir "${output}" DIRECTORY)
  file(MAKE_DIRECTORY "${output_dir}")

  if(TARGET petal-gen)
    set(generator "$<TARGET_FILE:petal-gen>")
    set(generator_dep petal-gen)
  else()
    set(generator_hints "")
    if(DEFINED petal_DIR)
      set(probe_dir "${petal_DIR}")
      foreach(step RANGE 1 6)
        get_filename_component(probe_dir "${probe_dir}" DIRECTORY)
        if(EXISTS "${probe_dir}/bin/petal-gen"
           OR EXISTS "${probe_dir}/bin/petal-gen.exe")
          list(APPEND generator_hints "${probe_dir}/bin")
          break()
        endif()
      endforeach()
    endif()

    find_program(PETAL_GEN_EXECUTABLE NAMES petal-gen HINTS ${generator_hints})
    if(NOT PETAL_GEN_EXECUTABLE)
      message(FATAL_ERROR
        "petal_add_cli: petal-gen not found. Build petal with "
        "-DPETAL_BUILD_CODEGEN=ON or add petal-gen to PATH.")
    endif()
    set(generator "${PETAL_GEN_EXECUTABLE}")
    set(generator_dep "")
  endif()

  set(generator_args "${spec}" -o "${output}")
  if(ARG_NAMESPACE)
    list(APPEND generator_args --namespace "${ARG_NAMESPACE}")
  endif()

  add_custom_command(
    OUTPUT "${output}"
    COMMAND "${generator}" ${generator_args}
    DEPENDS "${spec}" ${generator_dep}
    COMMENT "Generating CLI header ${output}"
    VERBATIM)

  if(TARGET petal-gen)
    add_dependencies(${target} petal-gen)
  endif()

  target_sources(${target} PRIVATE "${output}")
  target_include_directories(${target} PRIVATE "${output_dir}")
endfunction()
