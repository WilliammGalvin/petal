cmake_minimum_required(VERSION 3.23)
project(petal_consumer LANGUAGES CXX)

find_package(petal CONFIG REQUIRED)

add_executable(petal_consumer main.cpp)
target_link_libraries(petal_consumer PRIVATE petal::petal)
set_target_properties(petal_consumer PROPERTIES CXX_EXTENSIONS OFF)
