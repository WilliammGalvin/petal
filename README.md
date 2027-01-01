# petal

[![CI](https://github.com/WilliammGalvin/petal/actions/workflows/ci.yml/badge.svg)](https://github.com/WilliammGalvin/petal/actions)
[![Release](https://img.shields.io/github/v/release/WilliammGalvin/petal)](https://github.com/WilliammGalvin/petal/releases/latest)

Pretty CLI library for C++23. Declare commands with `constexpr` specs
or generate them from `.orchard` files with `petal gen`, render
beautiful terminal output, and ship interactive prompts. Header-mostly,
zero core dependencies beyond the standard library.

Full guides live at
**[petal.williamgalvin.me](https://petal.williamgalvin.me/)**.

## Install

Grab a prebuilt `petal` binary (Linux x86_64, macOS arm64, Windows x64),
make it executable, and put it on your `PATH`:

```bash
# Linux (x86_64)
curl -L -o petal https://github.com/WilliammGalvin/petal/releases/latest/download/petal-linux-x86_64
# macOS (Apple Silicon)
curl -L -o petal https://github.com/WilliammGalvin/petal/releases/latest/download/petal-macos-arm64
# Windows (x64, PowerShell)
curl -L -o petal.exe https://github.com/WilliammGalvin/petal/releases/latest/download/petal-windows-x64.exe

chmod +x petal
sudo mv petal /usr/local/bin/petal
petal version
```

Or build everything (library, demos, tests) from source. You need CMake 3.23+,
a C++23 compiler, and a supported platform (Linux, macOS, or Windows):

```bash
git clone https://github.com/WilliammGalvin/dotorchard.git ../dotorchard
git -C ../dotorchard checkout d40f7859840002b55b2077b8a7ce59e380495b00
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DPETAL_BUILD_CODEGEN=ON \
  -DORCHARD_DOT_SOURCE_DIR=../dotorchard
cmake --build build
ctest --test-dir build --output-on-failure
```

## Use it

The recommended route: describe the CLI once in `.orchard`, generate,
implement handlers:

```orchard
@cli
name = "my_app";
namespace = "my_app";
version = "1.2.3";

commands = [
  {
    name = "hello";
    description = "Say hello";
    aliases = ["hi"];
    options = [
      { long = "name"; short = "n"; description = "Name"; value_name = "NAME"; default = "world"; takes_value = true; },
      { long = "shout"; short = "s"; description = "Uppercase"; },
    ];
  },
];
```

```bash
petal gen my_app.cli.orchard -o my_app.cli.hpp
```

```cpp
#include "my_app.cli.hpp"

int my_app::cmd_hello(const petal::command_context &ctx) {
  // ctx.flag / ctx.count / ctx.value / ctx.values / ctx.value_as<T> / ...
  return 0;
}

int main(int argc, char **argv) { return my_app::run(argc, argv); }
```

Prefer writing the tables yourself? Everything the generator emits is
plain `constexpr`; see
[Declaring a CLI by hand](https://petal.williamgalvin.me/cli-spec/).

## Features

- **Spec-driven parsing**: `--k v`, `--k=v`, `-ov`, `-vvv`, `--no-*`,
  `--`, repeatable/counted/negatable/required/hidden options, typed
  `value_as<T>()`, and compile-time `static_assert` validation.
- **Aliases & nesting**: `greet` answers to `hello`/`hi`;
  `container ls` dispatches like `docker container ls`.
- **Built-in help & version**: `help`, `help <cmd>`, per-command
  `--help`, and opt-in `version` / `--version` / `-V`, in
  vertical/horizontal/auto layouts.
- **Render core** (`petal/render.hpp`): concept-based layout engine
  with `text`, stacks, `align`, `pad`, `repeat`, `box`, `rule`, `table`,
  `banner`, themes, CJK/emoji-aware widths, and color profiles that
  survive nesting (force one with `render_options::profile`).
- **Progress and live output**: `progress_bar` and `spinner` render
  nodes plus the stateful `live_region` writer for newline-free in-place
  updates (graceful no-op on non-TTY).
- **Interactive prompts**: free-text `line_input`/`get_text_input`,
  `multi_input` choices, and `get_bool_input`, on platform raw-mode
  input with TTY fallback.
- **Codegen**: `petal gen` plus the `petal_add_cli` CMake helper; the
  installed package works with plain `find_package(petal CONFIG
  REQUIRED)`.

## Examples

| Example | What it shows |
| --- | --- |
| `examples/cherry_cli_demo.cpp` + `cherry.cli.orchard` | Flagship demo: generated CLI (aliases, nesting, `version`), styled output, tables, boxes, interactive setup |
| `examples/format_demo.cpp` | The four formatting groups side by side; hand-written `constexpr` counterpart |
| `examples/render_demo.cpp` | Every render node across all four themes |
| [Showcase demos](examples/showcases.md) (`forge`, `bloom`, `ark`) | Three themed CLIs with screenshots: live progress, spinners, banners, prompts, dense tables |

`cherry_cli_demo` needs the codegen build (`-DPETAL_BUILD_CODEGEN=ON`
plus dotorchard, above); everything else builds anywhere (the showcase
headers are generated and checked in).

## Requirements

- CMake 3.23+
- A C++23 compiler (GCC 13+, Clang 17+, AppleClang 16+, or MSVC)
- Linux, macOS, or Windows (MSVC)
- On MSVC, compile with `/utf-8` (petal's own build sets it): without
  it, Unicode escapes in narrow string literals are encoded in the
  system code page instead of UTF-8

## License

MIT. See [LICENSE](LICENSE).
