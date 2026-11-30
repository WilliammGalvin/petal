include(GNUInstallDirs)

add_executable(petal-gen petal_gen.cpp)
target_link_libraries(petal-gen PRIVATE orchard::dot)
target_compile_features(petal-gen PRIVATE cxx_std_23)
set_target_properties(petal-gen PROPERTIES CXX_EXTENSIONS OFF)

target_compile_options(petal-gen PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall -Wextra -Wpedantic -Wshadow -Wconversion>
    $<$<CXX_COMPILER_ID:MSVC>:/W4 /permissive->
)
if(PETAL_WARNINGS_AS_ERRORS)
  target_compile_options(petal-gen PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Werror>
        $<$<CXX_COMPILER_ID:MSVC>:/WX>
    )
endif()

if(PETAL_INSTALL)
  install(TARGETS petal-gen RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()
