include(GNUInstallDirs)

# Shared generator core (spec load + validate + emit) behind `petal gen`
# and the legacy `petal-gen` wrapper. Note: the `petal` executable target
# is named `petal-cli` with OUTPUT_NAME `petal`, because the `petal`
# target name is taken by the library (src/).
add_library(petal_gen_action STATIC gen_action.cpp diagnostics.cpp)
target_link_libraries(petal_gen_action PUBLIC orchard::dot petal::petal)
target_compile_features(petal_gen_action PUBLIC cxx_std_23)
set_target_properties(petal_gen_action PROPERTIES CXX_EXTENSIONS OFF)

# Legacy entry point: `petal-gen <spec> ...` (prefer `petal gen`).
add_executable(petal-gen petal_gen.cpp)
target_link_libraries(petal-gen PRIVATE petal_gen_action)
target_compile_definitions(petal-gen PRIVATE "PETAL_VERSION=\"${PROJECT_VERSION}\"")
target_compile_features(petal-gen PRIVATE cxx_std_23)
set_target_properties(petal-gen PROPERTIES CXX_EXTENSIONS OFF)

# Canonical developer CLI, built on petal itself: `petal gen <spec> ...`.
add_executable(petal-cli petal.cpp)
target_link_libraries(petal-cli PRIVATE petal_gen_action petal::petal)
target_compile_features(petal-cli PRIVATE cxx_std_23)
target_compile_definitions(petal-cli PRIVATE "PETAL_VERSION=\"${PROJECT_VERSION}\"")
set_target_properties(petal-cli PROPERTIES OUTPUT_NAME petal CXX_EXTENSIONS OFF)

foreach(tool petal_gen_action petal-gen petal-cli)
  target_compile_options(${tool} PRIVATE
      $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall -Wextra -Wpedantic -Wshadow -Wconversion>
      $<$<CXX_COMPILER_ID:MSVC>:/W4 /permissive->
  )
  if(PETAL_WARNINGS_AS_ERRORS)
    target_compile_options(${tool} PRIVATE
          $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Werror>
          $<$<CXX_COMPILER_ID:MSVC>:/WX>
      )
  endif()
  if(PETAL_SANITIZERS AND CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
    target_compile_options(${tool} PRIVATE
          -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(${tool} PRIVATE -fsanitize=address,undefined)
  endif()
endforeach()

if(PETAL_SANITIZERS AND NOT CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
  message(WARNING
    "PETAL_SANITIZERS is only supported for GNU/Clang; ignoring the option")
endif()

if(PETAL_INSTALL)
  install(TARGETS petal-cli petal-gen RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()
