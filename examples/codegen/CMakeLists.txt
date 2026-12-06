if(NOT TARGET petal-cli AND NOT TARGET petal-gen)
  return()
endif()

add_executable(cherry_codegen main.cpp)
petal_add_cli(cherry_codegen SPEC cherry.cli.orchard)
target_link_libraries(cherry_codegen PRIVATE petal::petal)
set_target_properties(cherry_codegen PROPERTIES CXX_EXTENSIONS OFF)
