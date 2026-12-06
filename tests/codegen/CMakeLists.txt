if(NOT TARGET petal-gen)
  return()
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
