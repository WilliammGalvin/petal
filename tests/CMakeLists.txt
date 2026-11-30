add_executable(petal_tests test_petal.cpp)
target_link_libraries(petal_tests PRIVATE petal::petal)

add_test(NAME petal_tests COMMAND petal_tests)
