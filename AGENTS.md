# AGENTS.md

`petal` is a C++23, POSIX-only CLI/terminal library. The library is mostly
header-only under `include/petal/`; `src/` holds `petal.cpp` (empty),
`args_parser.cpp` (a standalone schema-less tokenizer), and
`command_parser.cpp` (the schema-aware parser used by `cli`).

## Build and verify

```sh
cmake -S . -B build        # top-level: Release, examples ON, tests ON
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/examples/cherry_cli_demo help
```

- Tests are an assert-based CTest target in `tests/` (`PETAL_BUILD_TESTS`, ON
  for top-level builds). There is no CI, linter, or formatter config.
  Verification is a clean build plus `ctest` plus the demo binary; exercise
  `init` manually in a real TTY when touching the UI code.
- `build/` and `.cache/` are local artifacts; never commit them.
- Warnings are `-Wall -Wextra -Wpedantic -Wshadow -Wconversion`; build with
  `-DPETAL_WARNINGS_AS_ERRORS=ON` to enforce before handing off.
- For a library-only check use `-DPETAL_BUILD_EXAMPLES=OFF
  -DPETAL_BUILD_TESTS=OFF`.

## CLI model

- A CLI config is a `constexpr` struct with `name`, an optional
  `static constexpr help_style help`, and a `commands` array. Each `command`
  may reference `std::span<const option>` and `std::span<const positional>`
  arrays.
- Those arrays must have static storage duration: `static constexpr` at
  namespace/class scope or inside a function. A plain local `constexpr` array
  makes the span non-constant and fails to compile.
- Handlers are `int(const command_context &)`. Use `flag`, `count`, `value`,
  `values`, `value_as<T>`, `positionals`, or `raw` on the context. Views and the
  context point into argv; do not retain them after the handler returns.
- The parser supports `--k v`, `--k=v`, `-o v`, `-ov`, `-o=v`, combined short
  flags, counted `-vvv`, repeatable values, `--no-*`, `--`, and a lone `-`.
  Repeating a non-repeatable option is an error, as are missing required
  options/positionals and unknown options.
- `-h`/`--help` is intercepted anywhere before `--`; `help <command>` also
  prints command help.
- Validation is compile-time (`static_assert`): `help`, `version`, and `-h` are
  reserved; long/short option names must be unique; `required` implies a value;
  `counted` and value are exclusive; `negatable` flags cannot take values or
  repeat; positionals must be unique, required-before-optional, with `variadic`
  last.
- `command.usage` replaces the entire suffix after `Usage: `.
- Help layout comes from `Config::help.layout`: `vertical`, `horizontal`, or
  `auto_`. Width resolution is `max_width` -> `COLUMNS` -> `ioctl(TIOCGWINSZ)`
  -> 80; the render helpers accept an explicit width for deterministic tests.
- `args_parser` remains a schema-less utility; `cli` does not use it.

## Layout

- `include/petal/petal.hpp` — header-only `cli<Config>`: command table,
  validation, dispatch, help entry points, `exit_ok`/`exit_usage`.
- `include/petal/input/` — `command_spec.hpp` (option/positional/help types),
  `command_context.hpp` (parsed values), `command_parser.cpp` (schema-aware
  parser), `args_parser` (standalone tokenizer), and `console_input` (POSIX
  `termios` raw mode, escape-sequence and UTF-8 key decoding).
- `include/petal/output/` — ANSI constants, color/text-modifier enums,
  `fg`/`bg`/`with_text`/`with_style`, `print`/`println`, and `help.hpp`
  (vertical/horizontal help rendering).
- `include/petal/ui/` — interactive prompts (`multi_input`, `get_bool_input`)
  layered on `console_input`.
- `examples/cherry_cli_demo.cpp` — canonical spec/handler usage and the de
  facto smoke test.

## Gotchas

- Public headers are listed explicitly in `src/CMakeLists.txt`. Add any new
  header to the `FILE_SET HEADERS` list or it will not be installed.
- `include/` is the only include root; include as `<petal/...>`.
- Linux/POSIX only: `<unistd.h>`, `<termios.h>`, and `isatty` are used
  directly. The MSVC branches in CMake are untested and will not currently
  build on Windows.
- Styling is auto-disabled when output is not a TTY or `NO_COLOR` is set.
  Missing escape codes in captured/piped output is expected, not a bug.
- Interactive prompts need a TTY; redirecting stdin will not behave as a
  scriptable input source. `multi_input::get_choice()` returns the starting
  index when stdin is not a TTY.
- README still overstates only two things: command aliases and nested
  subcommands. Everything else listed there is implemented.
