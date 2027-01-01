cmake_minimum_required(VERSION 3.23)

project(petal
    VERSION 2.0.1
    DESCRIPTION "Pretty CLI library for C++23"
    LANGUAGES CXX
)

# MSVC reads sources and encodes narrow string literals in the system
# code page by default, which mangles universal-character-name escapes
# (warning C4566, e.g. every emoji or combining mark written as \u/\U)
# into code page 1252 bytes. This project is UTF-8 end to end, so pin
# both charsets. add_compile_options is directory-scoped: it applies to
# every target built from this tree and never leaks into consumer
# projects.
if(MSVC)
    add_compile_options(/utf-8)
endif()

option(PETAL_BUILD_EXAMPLES
  "Build the example programs" ${PROJECT_IS_TOP_LEVEL})

option(PETAL_INSTALL
  "Generate install and export rules" ${PROJECT_IS_TOP_LEVEL})

option(PETAL_WARNINGS_AS_ERRORS
  "Treat compiler warnings as errors" OFF)

option(PETAL_BUILD_TESTS
  "Build the test suite" ${PROJECT_IS_TOP_LEVEL})

option(PETAL_BUILD_CODEGEN
  "Build petal + petal-gen for .orchard CLI specs" OFF)

option(PETAL_SANITIZERS
  "Build the petal library (and tools) with ASan+UBSan (GNU/Clang)" OFF)

if(PROJECT_IS_TOP_LEVEL)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  set(CMAKE_CXX_EXTENSIONS OFF)
  set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

  if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
  endif()
endif()

add_subdirectory(src)

if(PETAL_BUILD_CODEGEN)
  if(NOT TARGET orchard::dot)
    if(DEFINED ORCHARD_DOT_SOURCE_DIR)
      get_filename_component(ORCHARD_DOT_SOURCE_DIR
        "${ORCHARD_DOT_SOURCE_DIR}" ABSOLUTE)
      add_subdirectory("${ORCHARD_DOT_SOURCE_DIR}"
        "${CMAKE_BINARY_DIR}/_orchard_dot")
    else()
      find_package(orchard-dot CONFIG REQUIRED)
    endif()
  endif()

  add_subdirectory(tools)
  include(cmake/PetalCodegen.cmake)
endif()

if(PETAL_BUILD_EXAMPLES)
  add_subdirectory(examples)
endif()

if(PETAL_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

if(PETAL_INSTALL)
  include(GNUInstallDirs)
  include(CMakePackageConfigHelpers)

  set(PETAL_INSTALL_CMAKEDIR "${CMAKE_INSTALL_LIBDIR}/cmake/petal")

  install(TARGETS petal
        EXPORT petalTargets
        FILE_SET HEADERS
    )

  install(EXPORT petalTargets
        NAMESPACE petal::
        DESTINATION "${PETAL_INSTALL_CMAKEDIR}"
    )

  configure_package_config_file(
        cmake/petal_config.cmake.in
        "${CMAKE_CURRENT_BINARY_DIR}/petal-config.cmake"
        INSTALL_DESTINATION "${PETAL_INSTALL_CMAKEDIR}"
    )

  write_basic_package_version_file(
        "${CMAKE_CURRENT_BINARY_DIR}/petal-config-version.cmake"
        VERSION ${PROJECT_VERSION}
        COMPATIBILITY SameMajorVersion
    )

  install(FILES
        "${CMAKE_CURRENT_BINARY_DIR}/petal-config.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/petal-config-version.cmake"
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/PetalCodegen.cmake"
        DESTINATION "${PETAL_INSTALL_CMAKEDIR}"
    )

  install(FILES
        "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE"
        "${CMAKE_CURRENT_SOURCE_DIR}/README.md"
        DESTINATION "${CMAKE_INSTALL_DOCDIR}"
    )
endif()
