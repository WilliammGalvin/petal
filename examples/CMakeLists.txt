add_executable(render_demo render_demo.cpp)
target_link_libraries(render_demo PRIVATE petal::petal)

add_executable(format_demo format_demo.cpp)
target_link_libraries(format_demo PRIVATE petal::petal)

# Showcase demos declared in .orchard specs with checked-in generated
# headers (regenerate with `petal gen <name>.cli.orchard -o <name>.cli.hpp`),
# so they build without the codegen tooling. See examples/showcases.md.
foreach(showcase forge bloom ark)
  add_executable(${showcase}_demo ${showcase}_demo.cpp ${showcase}.cli.hpp)
  target_link_libraries(${showcase}_demo PRIVATE petal::petal)
endforeach()

# The cherry demo is declared in cherry.cli.orchard and generated with
# petal gen, so it builds with the codegen tooling. format_demo stays
# hand-written on purpose: it is the in-tree counterpart showing manual
# constexpr specs (see "Declaring a CLI by hand" in the docs).
if(TARGET petal-cli OR TARGET petal-gen)
  add_executable(cherry_cli_demo cherry_cli_demo.cpp)
  petal_add_cli(cherry_cli_demo SPEC cherry.cli.orchard)
  target_link_libraries(cherry_cli_demo PRIVATE petal::petal)
endif()
