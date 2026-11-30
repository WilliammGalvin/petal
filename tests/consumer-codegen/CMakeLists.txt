cmake_minimum_required(VERSION 3.23)
project(petal_codegen_consumer LANGUAGES CXX)

find_package(petal CONFIG REQUIRED)

add_executable(petal_codegen_consumer main.cpp)
petal_add_cli(petal_codegen_consumer SPEC consumer.cli.orchard)
target_link_libraries(petal_codegen_consumer PRIVATE petal::petal)
set_target_properties(petal_codegen_consumer PROPERTIES CXX_EXTENSIONS OFF)
