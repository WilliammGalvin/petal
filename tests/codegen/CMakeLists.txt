if(NOT TARGET petal-cli AND NOT TARGET petal-gen)
  return()
endif()

# Smoke coverage for the canonical `petal gen` entry point (petal-based CLI).
if(TARGET petal-cli)
  add_test(NAME petal_cli_gen_help
    COMMAND $<TARGET_FILE:petal-cli> gen --help)

  add_test(NAME petal_cli_version
    COMMAND $<TARGET_FILE:petal-cli> version)
  set_tests_properties(petal_cli_version
    PROPERTIES PASS_REGULAR_EXPRESSION "petal ${PROJECT_VERSION}")

  add_test(NAME petal_cli_rejects_reserved_command
    COMMAND $<TARGET_FILE:petal-cli> gen
            ${CMAKE_CURRENT_SOURCE_DIR}/invalid_reserved.cli.orchard
            -o ${CMAKE_CURRENT_BINARY_DIR}/cli_invalid_reserved.hpp)
  set_tests_properties(petal_cli_rejects_reserved_command
    PROPERTIES WILL_FAIL TRUE)
endif()

add_executable(petal_codegen_tests test_codegen.cpp)
petal_add_cli(petal_codegen_tests SPEC sample.cli.orchard)
target_link_libraries(petal_codegen_tests PRIVATE petal::petal)
add_test(NAME petal_codegen_tests COMMAND petal_codegen_tests)

add_test(NAME petal_codegen_rejects_duplicate_options
  COMMAND $<TARGET_FILE:petal-gen>
          ${CMAKE_CURRENT_SOURCE_DIR}/invalid_duplicate.cli.orchard
          -o ${CMAKE_CURRENT_BINARY_DIR}/invalid_duplicate.hpp)
set_tests_properties(petal_codegen_rejects_duplicate_options
  PROPERTIES WILL_FAIL TRUE)

add_test(NAME petal_codegen_rejects_positional_order
  COMMAND $<TARGET_FILE:petal-gen>
          ${CMAKE_CURRENT_SOURCE_DIR}/invalid_positionals.cli.orchard
          -o ${CMAKE_CURRENT_BINARY_DIR}/invalid_positionals.hpp)
set_tests_properties(petal_codegen_rejects_positional_order
  PROPERTIES WILL_FAIL TRUE)

add_test(NAME petal_codegen_rejects_unknown_schema_key
  COMMAND $<TARGET_FILE:petal-gen>
          ${CMAKE_CURRENT_SOURCE_DIR}/invalid_schema.cli.orchard
          -o ${CMAKE_CURRENT_BINARY_DIR}/invalid_schema.hpp)
set_tests_properties(petal_codegen_rejects_unknown_schema_key
  PROPERTIES WILL_FAIL TRUE)

add_test(NAME petal_codegen_rejects_reserved_command
  COMMAND $<TARGET_FILE:petal-gen>
          ${CMAKE_CURRENT_SOURCE_DIR}/invalid_reserved.cli.orchard
          -o ${CMAKE_CURRENT_BINARY_DIR}/invalid_reserved.hpp)
set_tests_properties(petal_codegen_rejects_reserved_command
  PROPERTIES WILL_FAIL TRUE)

add_test(NAME petal_codegen_rejects_alias_collision
  COMMAND $<TARGET_FILE:petal-gen>
          ${CMAKE_CURRENT_SOURCE_DIR}/invalid_alias.cli.orchard
          -o ${CMAKE_CURRENT_BINARY_DIR}/invalid_alias.hpp)
set_tests_properties(petal_codegen_rejects_alias_collision
  PROPERTIES WILL_FAIL TRUE)

add_test(NAME petal_codegen_rejects_nested_positionals
  COMMAND $<TARGET_FILE:petal-gen>
          ${CMAKE_CURRENT_SOURCE_DIR}/invalid_nested.cli.orchard
          -o ${CMAKE_CURRENT_BINARY_DIR}/invalid_nested.hpp)
set_tests_properties(petal_codegen_rejects_nested_positionals
  PROPERTIES WILL_FAIL TRUE)

add_test(NAME petal_codegen_rejects_version_command
  COMMAND $<TARGET_FILE:petal-gen>
          ${CMAKE_CURRENT_SOURCE_DIR}/invalid_version.cli.orchard
          -o ${CMAKE_CURRENT_BINARY_DIR}/invalid_version.hpp)
set_tests_properties(petal_codegen_rejects_version_command
  PROPERTIES WILL_FAIL TRUE)

add_test(NAME petal_codegen_rejects_missing_directive
  COMMAND $<TARGET_FILE:petal-gen>
          ${CMAKE_CURRENT_SOURCE_DIR}/invalid_nodirective.cli.orchard
          -o ${CMAKE_CURRENT_BINARY_DIR}/invalid_nodirective.hpp)
set_tests_properties(petal_codegen_rejects_missing_directive
  PROPERTIES WILL_FAIL TRUE)

add_test(NAME petal_codegen_rejects_unknown_tag
  COMMAND $<TARGET_FILE:petal-gen>
          ${CMAKE_CURRENT_SOURCE_DIR}/invalid_tag.cli.orchard
          -o ${CMAKE_CURRENT_BINARY_DIR}/invalid_tag.hpp)
set_tests_properties(petal_codegen_rejects_unknown_tag
  PROPERTIES WILL_FAIL TRUE)
