add_library(petal
    petal.cpp
    input/args_parser.cpp
    input/command_parser.cpp
)

# Exactly one platform backend per build. Each backend source also carries
# its own _WIN32 guard, so the wrong file for the host is an empty TU even
# if it is ever compiled by accident; this selection keeps it from being
# compiled at all.
if(WIN32)
    target_sources(petal PRIVATE platform/terminal_windows.cpp)
else()
    target_sources(petal PRIVATE platform/terminal_posix.cpp)
endif()
add_library(petal::petal ALIAS petal)

target_sources(petal
    PUBLIC
        FILE_SET HEADERS
        BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
        FILES
            "${PROJECT_SOURCE_DIR}/include/petal/petal.hpp"
            "${PROJECT_SOURCE_DIR}/include/petal/input/args_parser.hpp"
            "${PROJECT_SOURCE_DIR}/include/petal/input/command_context.hpp"
            "${PROJECT_SOURCE_DIR}/include/petal/input/command_parser.hpp"
            "${PROJECT_SOURCE_DIR}/include/petal/input/command_spec.hpp"
            "${PROJECT_SOURCE_DIR}/include/petal/input/console_input.hpp"
            "${PROJECT_SOURCE_DIR}/include/petal/platform/terminal.hpp"
            "${PROJECT_SOURCE_DIR}/include/petal/output/ansi.hpp"
            "${PROJECT_SOURCE_DIR}/include/petal/output/color.hpp"
            "${PROJECT_SOURCE_DIR}/include/petal/output/help.hpp"
            "${PROJECT_SOURCE_DIR}/include/petal/output/print.hpp"
            "${PROJECT_SOURCE_DIR}/include/petal/output/text.hpp"
            "${PROJECT_SOURCE_DIR}/include/petal/render.hpp"
            "${PROJECT_SOURCE_DIR}/include/petal/render/banner.hpp"
            "${PROJECT_SOURCE_DIR}/include/petal/render/box.hpp"
            "${PROJECT_SOURCE_DIR}/include/petal/render/core.hpp"
            "${PROJECT_SOURCE_DIR}/include/petal/render/layout.hpp"
            "${PROJECT_SOURCE_DIR}/include/petal/render/progress.hpp"
            "${PROJECT_SOURCE_DIR}/include/petal/render/repeat.hpp"
            "${PROJECT_SOURCE_DIR}/include/petal/render/rule.hpp"
            "${PROJECT_SOURCE_DIR}/include/petal/render/stack.hpp"
            "${PROJECT_SOURCE_DIR}/include/petal/render/table.hpp"
            "${PROJECT_SOURCE_DIR}/include/petal/render/text.hpp"
            "${PROJECT_SOURCE_DIR}/include/petal/ui/bool_input.hpp"
            "${PROJECT_SOURCE_DIR}/include/petal/ui/dialog_input.hpp"
            "${PROJECT_SOURCE_DIR}/include/petal/ui/line_input.hpp"
            "${PROJECT_SOURCE_DIR}/include/petal/ui/multi_input.hpp"
)

target_compile_features(petal PUBLIC cxx_std_23)

target_compile_options(petal PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall -Wextra -Wpedantic -Wshadow -Wconversion>
    $<$<CXX_COMPILER_ID:MSVC>:/W4 /permissive->
)
if(PETAL_WARNINGS_AS_ERRORS)
  target_compile_options(petal PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Werror>
        $<$<CXX_COMPILER_ID:MSVC>:/WX>
    )
endif()
if(PETAL_SANITIZERS)
  if(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
    # Compile options stay PRIVATE on purpose: most of petal is headers, and
    # ASan-instrumenting a consumer TU breaks the address-comparing
    # static_asserts in cli<Config> (handler == nullptr, find() != nullptr
    # are not constant expressions under ASan). Link options are PUBLIC so
    # executable links against this static library still pull in the
    # sanitizer runtime; their own TUs compile uninstrumented.
    target_compile_options(petal PRIVATE
        -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(petal PUBLIC -fsanitize=address,undefined)
  else()
    message(WARNING
      "PETAL_SANITIZERS is only supported for GNU/Clang; ignoring the option")
  endif()
endif()

set_target_properties(petal PROPERTIES
    VERSION   ${PROJECT_VERSION}
    SOVERSION ${PROJECT_VERSION_MAJOR}
    EXPORT_NAME petal
    WINDOWS_EXPORT_ALL_SYMBOLS ON
    CXX_EXTENSIONS OFF
)
