add_executable(petal_tests test_petal.cpp)
target_link_libraries(petal_tests PRIVATE petal::petal)
add_test(NAME petal_tests COMMAND petal_tests)

add_executable(petal_render_tests test_render.cpp)
target_link_libraries(petal_render_tests PRIVATE petal::petal)
add_test(NAME petal_render_tests COMMAND petal_render_tests)

add_subdirectory(codegen)
