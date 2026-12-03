# petal

[![CI](https://github.com/WilliammGalvin/petal/actions/workflows/ci.yml/badge.svg)](https://github.com/WilliammGalvin/petal/actions/workflows/ci.yml)

Pretty CLI library for C++23.

> petal 1.0.0 is the first stable release (2026-12-03). The public API
> (`cli<Config>` specs, `command_context`, help layouts, the render core,
> and `petal-gen` codegen) is stable within major version 1.x.

## Requirements

- CMake 3.23+
- A C++23 compiler (GCC 13+, Clang 17+, or AppleClang 16+)
- A POSIX platform (Linux, macOS). Windows is not supported.

The core library has no dependencies beyond the C++ standard library and
POSIX (`<unistd.h>`, `<termios.h>`). Code generation via `petal-gen`
optionally requires [dotorchard](https://github.com/WilliammGalvin/dotorchard).

## Install

From a release tarball or checkout:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
cmake --install build --prefix /usr/local
```

Then consume the installed package:

```cmake
find_package(petal CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE petal::petal)
```

SPDX: `MIT`. See [LICENSE](LICENSE).

## Features

### CLI input

Commands and options are declared with `constexpr` specs.

Positional arguments may appear before or after options; `--` ends option
parsing.

**Flags and options**:
Long form: `--output file.txt` or `--output=file.txt`
Short form: `-o file.txt`, `-ofile.txt`, or `-o=file.txt`
Boolean flags: `--verbose` or `-v`, also negations like `--no-color`
Combined short flags: `-abc`, equals `-a -b -c`
Counted flags: `-vvv` for verbosity levels
Repeatable options: `--include a --include b`
Required options, defaults, and typed access via `value_as<T>()`

**Help**:
Built-in `help` command and per-command `--help`, generated from the specs.
Option lists render vertically, horizontally, or automatically to the terminal
width. The format is selected with `help_style` in the CLI config.

Not yet implemented: command aliases and nested subcommands like
`docker container ls`.

### Rendering

`petal/render.hpp` provides a small concept-based layout engine: `text`,
`vertical`/`horizontal`, `align`, `pad`, `repeat`, themes, and
`draw`/`render_to_string`. Custom nodes only need to satisfy the `renderable`
concept. Boxes, rules, ASCII-art banners, and tables are next.

### Generating a CLI from `.orchard`

With `PETAL_BUILD_CODEGEN=ON`, `petal-gen` turns an `.orchard` spec into a C++
header containing the CLI specs, handler declarations, and a `run` helper:

```orchard
name = "my_app";
namespace = "my_app";

help { layout = "auto"; }

commands = [
  {
    name = "hello";
    description = "Say hello";
    options = [
      { long = "name"; short = "n"; description = "Name"; value_name = "NAME"; default = "world"; takes_value = true; },
      { long = "shout"; short = "s"; description = "Uppercase"; },
    ];
    positionals = [
      { name = "extra"; description = "Extra names"; variadic = true; },
    ];
  },
];
```

```sh
petal-gen my_app.cli.orchard -o my_app.cli.hpp
```

```cpp
#include "my_app.cli.hpp"

int my_app::cmd_hello(const petal::command_context &ctx) {
  // ...
  return 0;
}

int main(int argc, char **argv) { return my_app::run(argc, argv); }
```

Handler names default to `cmd_<command>` and can be overridden with `handler`.
Without `namespace`, the generated namespace is `<sanitized name>_cli`.

CMake integration:

```cmake
find_package(petal CONFIG REQUIRED)

add_executable(my_app main.cpp)
petal_add_cli(my_app SPEC my_app.cli.orchard)
target_link_libraries(my_app PRIVATE petal::petal)
```

## Building

Requires CMake 3.23+ and a C++23 compiler:

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

For code generation, also point at dotorchard:

```sh
cmake -S . -B build -DPETAL_BUILD_CODEGEN=ON \
  -DORCHARD_DOT_SOURCE_DIR=../dotorchard
```

Or omit `ORCHARD_DOT_SOURCE_DIR` and provide an installed `orchard-dot` via
`CMAKE_PREFIX_PATH`.
