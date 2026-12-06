add_executable(cherry_cli_demo cherry_cli_demo.cpp)
target_link_libraries(cherry_cli_demo PRIVATE petal::petal)

add_executable(render_demo render_demo.cpp)
target_link_libraries(render_demo PRIVATE petal::petal)

add_executable(format_demo format_demo.cpp)
target_link_libraries(format_demo PRIVATE petal::petal)

if(TARGET petal-cli OR TARGET petal-gen)
  add_subdirectory(codegen)
endif()
