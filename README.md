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

`petal/render.hpp` provides a small concept-based layout engine. A node
satisfies `renderable` when it provides `measure(const context&)` and
`render(const context&, std::ostream&)`; entry points are
`draw(node, out, {.width, .palette})` and `render_to_string(node, opts)`.
Custom nodes only need to satisfy the `renderable` concept. All nodes
respect `context.width` (wrapping or shrinking to fit) and `context.palette`.

Four formatting option groups are available out of the box:

**(a) Help layouts** — option lists render `vertical`, `horizontal`, or
`auto_` (horizontal when wide, vertical fallback when narrow) via
`help_style` in the CLI config; width resolves as `max_width` -> `COLUMNS`
-> `ioctl(TIOCGWINSZ)` -> 80:

```cpp
struct my_cli {
  static constexpr std::string_view name = "demo";
  static constexpr help_style help{.layout = help_layout::horizontal,
                                   .max_width = 100};
  // ...
};
```

**(b) Themes** — `themes::plain`, `themes::dark`, plus `themes::light` and
`themes::high_contrast`. Themes are `constexpr` structs, so custom palettes
are a one-liner:

```cpp
inline constexpr petal::render::theme brand{
    petal::render::themes::dark.border,
    petal::style{.fg = petal::color::magenta,
                 .tm = petal::text_modifier::bold},
    petal::render::themes::dark.option,
    petal::render::themes::dark.description,
    petal::render::themes::dark.muted};

petal::render::draw(node, std::cout, {.width = 60, .palette = &brand});
```

**(c) Text styles** — `fg`/`bg` (with `bright`), `with_text` modifiers, and
`with_style` combine `color` + `text_modifier` on any value:

```cpp
std::cout << fg("normal", color::red) << ' '
          << fg("bright", color::red, true) << ' '
          << with_text("bold+underline",
                       text_modifier::bold | text_modifier::underline)
          << '\n';
```

Styling is auto-disabled when output is not a TTY or `NO_COLOR` is set.

**(d) Layout nodes** — `text`, `vertical`/`horizontal` (`vstack`/`hstack`),
`align<alignment>`, `pad`, `repeat`, plus:

```cpp
namespace r = petal::render;
// Bordered container: single/double_line/rounded/ascii + title + padding.
r::draw(r::box<r::border_style::rounded>(r::text("hello"), {.title = "hi"}),
        std::cout, {.width = 20});
// Horizontal rule, optional label: "─── hi ───".
r::draw(r::rule({.label = "hi"}), std::cout, {.width = 10});
// Grid table with per-column alignment, header style, borders toggle.
r::draw(r::table({{"name", "age"}, {"ada", "36"}}, {.header = true}),
        std::cout, {.width = 20});
// Block-letter banner from the built-in 5x5 font (no data files).
r::draw(r::banner("PETAL"), std::cout, {.width = 40});
```

See `examples/render_demo.cpp` (every node across all four themes) and
`examples/format_demo.cpp` (all four option groups in one program).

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

## Compile-time customization

Everything user-facing is constexpr-configurable with `static_assert`
diagnostics. There are no runtime config files: the CLI table, help style,
usage/epilog overrides, handler types, text styles, themes, and layout
policies are all compile-time values.

### Audit: what is compile-time vs runtime

Compile-time (fails to compile with a `static_assert` message when wrong):

- CLI: `Config::name`, `commands` table, per-command `options`/`positionals`
  arrays, `help_style` (`layout`, `max_width`, `indent`, `column_gap`,
  `show_defaults`), `command::usage`/`command::epilog` overrides, handler
  function-pointer types.
- Validation: non-empty names without whitespace, unique command/option/
  positional names, `help`/`version`/`-h` reserved, `required` implies
  `takes_value`, `counted` exclusive with values, `negatable` flags take no
  values and do not repeat, positionals required-before-optional with
  `variadic` last, every command has a handler.
- Style/theme: `style{fg, bg, bright_fg, bright_bg, tm}`,
  `theme{border, heading, option, description, muted}`, `themes::plain` and
  `themes::dark`.
- Layout: `align<A>` policy, `spacing`, `padding`, stack gap values,
  `repeat` count/factory shape (`node_factory`: deterministic,
  const-callable, returning a `renderable`).

Runtime boundary (stays runtime, as it must):

- `argv` parsing (`cli::run`/`dispatch`, `parse_command`), `ostream` output
  (`print_help`, `render_help`, `draw`/`render_to_string`, wrapping).
- Width resolution: `max_width` -> `COLUMNS` -> `ioctl(TIOCGWINSZ)` -> `80`;
  pass an explicit width for deterministic tests.
- Allowed runtime inputs only: `COLUMNS`, `NO_COLOR`/TTY detection
  (`isatty`), and `argv`. No `getenv` config files, JSON, or TOML: `grep`
  shows only `COLUMNS`/`NO_COLOR` plus TTY/`ioctl` detection.

Static-storage requirement: `command::options`/`positionals` are
`std::span` views. Backing arrays need static storage duration:

```cpp
// Namespace scope: `constexpr` already has static storage, but spell it
// `static constexpr` to document the requirement.
static constexpr std::array<petal::option, 1> opts{{
    {.long_name = "jobs", .short_name = 'j', .value_name = "N",
     .default_value = "4", .flags = petal::option_flag::takes_value},
}};

// Inside a function: `static` is REQUIRED. A plain local `constexpr`
// array has automatic storage duration, so the span into it is not a
// constant expression and the view would dangle on return.
```

### Example 1: custom help layout

```cpp
#include <petal/petal.hpp>

static constexpr std::array<petal::option, 1> build_opts{{
    {.long_name = "jobs", .short_name = 'j', .description = "Parallel jobs",
     .value_name = "N", .default_value = "4",
     .flags = petal::option_flag::takes_value},
}};

int cmd_build(const petal::command_context &ctx);

struct my_cli {
  static constexpr std::string_view name = "demo";
  static constexpr petal::help_style help{
      .layout = petal::help_layout::vertical, .max_width = 100};
  static constexpr std::array<petal::command, 1> commands{{
      {.name = "build", .description = "Build things",
       .options = build_opts, .handler = &cmd_build},
  }};
};

using app = petal::cli<my_cli>;
static_assert(app::command_count() == 1);
```

### Example 2: custom theme

```cpp
#include <petal/render.hpp>

inline constexpr petal::render::theme accent{
    .border = petal::style{.fg = petal::color::blue},
    .heading = petal::style{.fg = petal::color::cyan,
                            .tm = petal::text_modifier::bold},
    .option = petal::style{.fg = petal::color::yellow},
};

static_assert(accent.heading.fg == petal::color::cyan);

std::string out = petal::render::render_to_string(
    petal::render::text("hello"), {.width = 80, .palette = &accent});
```

### Example 3: custom command table with usage override

```cpp
static constexpr std::array<petal::positional, 1> deploy_positionals{{
    {.name = "env", .description = "Target environment", .required = true},
}};

struct deploy_cli {
  static constexpr std::string_view name = "demo";
  static constexpr std::array<petal::command, 1> commands{{
      {.name = "deploy", .description = "Deploy things",
       .positionals = deploy_positionals,
       .usage = "demo deploy [--force] <env>",
       .epilog = "Run `demo help deploy` for details.",
       .handler = &cmd_deploy},
  }};
};
```

Invalid configs fail at compile time, for example a command named
`"version"`, duplicate option names, or `required` without `takes_value`
(each diagnosed with a `petal: ...` `static_assert` message).

## Building

Requires CMake 3.23+ and a C++23 compiler:

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

### Dependencies

Core (`petal::petal` with `PETAL_BUILD_CODEGEN=OFF`, the default) needs only
the C++ standard library and POSIX (`<unistd.h>`, `<termios.h>`). No package
fetches, no network access, no third-party includes.

Code generation (`-DPETAL_BUILD_CODEGEN=ON`, for `petal-gen` +
`petal_add_cli`) additionally requires
[dotorchard](https://github.com/WilliammGalvin/dotorchard) v0.2.1:

For code generation, also point at dotorchard:

```sh
cmake -S . -B build -DPETAL_BUILD_CODEGEN=ON \
  -DORCHARD_DOT_SOURCE_DIR=../dotorchard
```

Or omit `ORCHARD_DOT_SOURCE_DIR` and provide an installed `orchard-dot` via
`CMAKE_PREFIX_PATH`.
