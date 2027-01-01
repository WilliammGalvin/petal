add_executable(petal_tests test_petal.cpp)
target_link_libraries(petal_tests PRIVATE petal::petal)
add_test(NAME petal_tests COMMAND petal_tests)

add_executable(petal_render_tests test_render.cpp)
target_link_libraries(petal_render_tests PRIVATE petal::petal)
add_test(NAME petal_render_tests COMMAND petal_render_tests)

add_executable(petal_color_tests test_color.cpp)
target_link_libraries(petal_color_tests PRIVATE petal::petal)
add_test(NAME petal_color_tests COMMAND petal_color_tests)

add_executable(petal_progress_tests test_progress.cpp)
target_link_libraries(petal_progress_tests PRIVATE petal::petal)
add_test(NAME petal_progress_tests COMMAND petal_progress_tests)

add_subdirectory(codegen)

# --- Negative compilation tests -------------------------------------------
# Each tests/negative/<case>.cpp must NOT compile, and must fail for the
# intended static_assert reason (the expected message fragment is checked
# against the configure-time try_compile log). The CTest entries rebuild
# the same mini-project targets with WILL_FAIL, so a regression that makes
# a case compile again fails the test run even without reconfiguring.
set(PETAL_NEGATIVE_CASES
  "reserved_command_name|must not be reserved words"
  "duplicate_commands|must be unique within each"
  "duplicate_alias|must be unique within each"
  "required_without_value|required implies a"
  "counted_with_value|counted and value are exclusive"
  "negatable_with_value|negatable flags"
  "reserved_option|'-V' are reserved"
  "reserved_short|'-V' are reserved"
  "duplicate_option|valid, unique names"
  "leaf_without_handler|every leaf command must have a handler"
  "branching_positionals|no positionals on branching commands"
  "positional_order|required must come before optional"
  "variadic_not_last|variadic must be last"
)

foreach(petal_negative_entry IN LISTS PETAL_NEGATIVE_CASES)
  string(REPLACE "|" ";" petal_negative_parts "${petal_negative_entry}")
  list(GET petal_negative_parts 0 petal_negative_case)
  list(GET petal_negative_parts 1 petal_negative_expect)
  set(petal_negative_bindir
    "${CMAKE_CURRENT_BINARY_DIR}/negative/${petal_negative_case}")
  # Alternate try_compile signature (works on CMake >= 3.23, the project
  # floor): result, bindir, srcdir, project name, target.
  try_compile(petal_negative_${petal_negative_case}_compiled
    "${petal_negative_bindir}"
    "${CMAKE_CURRENT_SOURCE_DIR}/negative"
    petal_negative_case negative_case
    CMAKE_FLAGS
      "-DNEGATIVE_SRC=${CMAKE_CURRENT_SOURCE_DIR}/negative/${petal_negative_case}.cpp"
      "-DPETAL_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
    OUTPUT_VARIABLE petal_negative_${petal_negative_case}_output)
  if(petal_negative_${petal_negative_case}_compiled)
    message(FATAL_ERROR
      "negative test '${petal_negative_case}' compiled but must fail; "
      "see ${petal_negative_bindir}")
  endif()
  string(FIND "${petal_negative_${petal_negative_case}_output}"
    "${petal_negative_expect}" petal_negative_found)
  if(petal_negative_found EQUAL -1)
    message(FATAL_ERROR
      "negative test '${petal_negative_case}' failed without the expected "
      "diagnostic '${petal_negative_expect}'; log follows:\n"
      "${petal_negative_${petal_negative_case}_output}")
  endif()
  add_test(NAME petal_negative_${petal_negative_case}
    COMMAND ${CMAKE_COMMAND} --build "${petal_negative_bindir}"
            --target negative_case)
  set_tests_properties(petal_negative_${petal_negative_case}
    PROPERTIES WILL_FAIL TRUE)
endforeach()

# --- Consumer modes: FetchContent + add_subdirectory ----------------------
# Each consumer is a standalone project configured, built, and run as
# ordered CTest steps with build trees under the test binary dir. The
# installed-prefix consumers (tests/consumer, tests/consumer-codegen) are
# unchanged and exercised by CI.
if(WIN32)
  set(petal_consumer_exe_ext ".exe")
else()
  set(petal_consumer_exe_ext "")
endif()

# Multi-config generators (Visual Studio) put built executables under a
# per-configuration subdirectory and would build Debug by default, so
# the build step pins the configuration ctest runs (-C Release) and the
# run step looks inside that subdirectory. Single-config generators keep
# the bindir root and ignore --config.
get_property(petal_multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(petal_multi_config)
  set(petal_consumer_config_dir "$<CONFIG>")
  set(petal_consumer_build_config --config "$<CONFIG>")
else()
  set(petal_consumer_config_dir "")
  set(petal_consumer_build_config "")
endif()

foreach(petal_consumer IN ITEMS fetchcontent subdir)
  set(petal_consumer_bindir
    "${CMAKE_CURRENT_BINARY_DIR}/consumer-${petal_consumer}")
  set(petal_consumer_exe
    "${petal_consumer_bindir}/${petal_consumer_config_dir}/petal_consumer_${petal_consumer}${petal_consumer_exe_ext}")
  add_test(NAME petal_consumer_${petal_consumer}_configure
    COMMAND ${CMAKE_COMMAND}
            -S "${CMAKE_CURRENT_SOURCE_DIR}/consumer-${petal_consumer}"
            -B "${petal_consumer_bindir}"
            "-DPETAL_REPO_DIR=${PROJECT_SOURCE_DIR}"
            "-DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE}")
  add_test(NAME petal_consumer_${petal_consumer}_build
    COMMAND ${CMAKE_COMMAND} --build "${petal_consumer_bindir}"
            ${petal_consumer_build_config})
  add_test(NAME petal_consumer_${petal_consumer}_run
    COMMAND "${petal_consumer_exe}" hello)
  set_tests_properties(petal_consumer_${petal_consumer}_run
    PROPERTIES PASS_REGULAR_EXPRESSION "${petal_consumer} petal works"
               DEPENDS petal_consumer_${petal_consumer}_build)
  set_tests_properties(petal_consumer_${petal_consumer}_build
    PROPERTIES DEPENDS petal_consumer_${petal_consumer}_configure)
endforeach()
