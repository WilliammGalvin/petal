# AGENTS.md

`petal` is a C++23, POSIX-only CLI/terminal library. Almost the whole library is
header-only under `include/petal/`; `src/` only has an empty `petal.cpp` and a
standalone `args_parser.cpp`.

## Build and verify

```sh
cmake -S . -B build        # top-level: Release, examples ON, tests ON, compile_commands.json
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/examples/cherry_cli_demo help
```

- Tests are a small assert-based CTest target in `tests/` (`PETAL_BUILD_TESTS`,
  ON for top-level builds). There is no CI, linter, or formatter config.
  Verification is a clean build plus `ctest` plus the demo binary; exercise
  `init` manually in a real TTY when touching the UI code.
- `build/` and `.cache/` are local artifacts; never commit them.
- Warnings are `-Wall -Wextra -Wpedantic -Wshadow -Wconversion`; build with
  `-DPETAL_WARNINGS_AS_ERRORS=ON` to enforce before handing off.
- To check only the library, configure with `-DPETAL_BUILD_EXAMPLES=OFF`.

## README is aspirational, not current behavior

The README advertises flags, options, subcommands, aliases, and counted flags,
but none of that is implemented yet:

- `petal::cli<Config>` resolves exactly one top-level command and passes the
  remaining argv verbatim to the command's `handler_fn` (`int(args_view)`).
- `petal::args_parser` tokenizes positionals and short/long flags, but `cli`
  does not use it and it only binds inline values (`--key=value`, `-o=value`).
- Treat README bullets as design intent. Check the headers before assuming a
  documented feature works.

## Layout

- `include/petal/petal.hpp` — header-only `cli<Config>`: constexpr command table,
  static-assert validation, help output, dispatch, `exit_ok`/`exit_usage`.
- `include/petal/input/` — `args_parser` (standalone tokenizer, not wired into
  `cli`) and `console_input` (POSIX `termios` raw mode, escape-sequence and
  UTF-8 key decoding).
- `include/petal/output/` — raw ANSI constants, color/text-modifier enums,
  `fg`/`bg`/`with_text`/`with_style`, `print`/`println`.
- `include/petal/ui/` — interactive prompts (`multi_input`, `get_bool_input`)
  layered on `console_input`.
- `examples/cherry_cli_demo.cpp` — canonical usage of the API and the de facto
  smoke test.

## Gotchas

- Public headers are listed explicitly in `src/CMakeLists.txt`. Add any new
  header to the `FILE_SET HEADERS` list or it will not be installed.
- `include/` is the only include root; include as `<petal/...>`.
- Linux/POSIX only: `<unistd.h>`, `<termios.h>`, and `isatty` are used
  directly. The MSVC branches in CMake are untested and will not currently
  build on Windows.
- Styling is auto-disabled when output is not a TTY or `NO_COLOR` is set. Missing
  escape codes in captured/piped output is expected, not a bug.
- Interactive prompts need a TTY; redirecting stdin will not behave as a
  scriptable input source. `multi_input::get_choice()` returns the starting
  index when stdin is not a TTY.
- `args_parser` is schema-less: spaced option values (`--key value`) are treated
  as separate positional tokens, and `-abc` is always combined short flags.
  Binding spaced/attached values needs the future option model.
