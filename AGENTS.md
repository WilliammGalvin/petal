# AGENTS.md

`petal` is a C++23 CLI/terminal library for Linux, macOS, and Windows
(project version 2.0.0). The library is mostly header-only under
`include/petal/`; all OS terminal APIs go through the platform seam
(`include/petal/platform/terminal.hpp`, backends in `src/platform/`);
`src/` also holds `petal.cpp` (empty), `args_parser.cpp` (a standalone
schema-less tokenizer), and `command_parser.cpp` (the schema-aware
parser used by `cli`).

## Build and verify

```sh
cmake -S . -B build -DPETAL_BUILD_CODEGEN=ON \
  -DORCHARD_DOT_SOURCE_DIR=../dotorchard
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/examples/cherry_cli_demo help
```

- Tests are assert-based CTest targets in `tests/` (`petal_tests`,
  `petal_render_tests`, `petal_color_tests` (`tests/test_color.cpp`),
  `petal_progress_tests` (`tests/test_progress.cpp`), negative-compile
  `try_compile` cases in `tests/negative/`, golden codegen diff and
  `petal_codegen_tests` when codegen is enabled, plus FetchContent /
  `add_subdirectory` consumer tests; `PETAL_BUILD_TESTS` is ON for
  top-level builds (46 CTests green locally at stage 7). Verification is
  a clean build plus `ctest` plus the demo binaries; exercise `init`
  manually in a real TTY when touching the UI code.
- CI is `.github/workflows/ci.yml`: pinned Ubuntu GCC/Clang with
  warnings-as-errors, macOS (`macos-26`, AppleClang, werror ON), Windows
  (`windows-2025-vs2026`, MSVC `/WX`), a Linux Clang sanitizer job, and a
  Linux codegen job. The Windows/macOS jobs are defined but their first
  remote runs had not yet been observed green when stage 7 landed —
  treat them as pending verification, not proven. Codegen pins dotorchard
  at the verified flat-schema revision (see the `Checkout dotorchard`
  step — upstream has no v2.0.0 branch and main is the old schema line).
  Releases ship prebuilt `petal` binaries via
  `.github/workflows/release.yml` (tag `v*` → Linux/macOS `petal` assets,
  `petal-windows-x64.exe`, plus a README.md on the GitHub release).
  Both jobs install the project and build `tests/consumer` (plus
  `tests/consumer-codegen` in the codegen job). A `.clang-format` config
  (LLVM-derived, 2-space, 80-column) exists; stage 7 formatted only
  touched files, so there is deliberately no repo-wide CI format check
  yet (untouched legacy files would fail it).
- `build/`, `build-codegen/`, and `.cache/` are local artifacts; never commit
  them.
- Warnings are `-Wall -Wextra -Wpedantic -Wshadow -Wconversion`; build with
  `-DPETAL_WARNINGS_AS_ERRORS=ON` to enforce before handing off.
- For a library-only check use `-DPETAL_BUILD_EXAMPLES=OFF
  -DPETAL_BUILD_TESTS=OFF`.
- Codegen is optional and depends on dotorchard v2.0.0 (flat schemas, no
  `fields {}` wrapper):
  ```sh
  cmake -S . -B build -DPETAL_BUILD_CODEGEN=ON \
    -DORCHARD_DOT_SOURCE_DIR=../dotorchard
  ```
  Or omit `ORCHARD_DOT_SOURCE_DIR` and provide an installed `orchard-dot`
  through `CMAKE_PREFIX_PATH`.

## CLI model

- A CLI config is a `constexpr` struct with `name`, an optional
  `static constexpr std::string_view version`, an optional
  `static constexpr help_style help`, and a `commands` array. Each `command`
  may reference `std::span<const option>`, `std::span<const positional>`,
  `std::span<const std::string_view>` (`aliases`), and
  `std::span<const command>` (`subcommands`) arrays.
- Those arrays must have static storage duration: `static constexpr` at
  namespace/class scope or inside a function. A plain local `constexpr` array
  makes the span non-constant and fails to compile.
- Handlers are `int(const command_context &)`. Use `flag`, `count`, `value`,
  `values`, `value_as<T>`, `positionals`, or `raw` on the context. Views and the
  context point into argv; do not retain them after the handler returns.
- Leaf commands must have a handler; branching commands with `subcommands`
  may omit it (`nullptr`) and dispatch to children. Branching commands cannot
  have `positionals` (remaining words are subcommand names).
- Aliases are alternative names for a command (`aliases = {"hi"}`); `find()`
  resolves names and aliases, `help <alias>` works, and help lists
  `name, alias…`. Aliases must be valid, non-reserved, and unique within their
  level.
- Nested subcommands work like `docker container ls`: `command ls` under
  `command container` dispatches on `argv[1]`, `argv[2]`, …; `help container`,
  `help container ls`, and `container --help` all render. Help usage for a
  branch is `<prog> <cmd> <subcommand> [args...]`.
- Version is opt-in: `static constexpr std::string_view version = "1.0.0"`.
  When present, `version`, `--version`, and `-V` print `<name> <version>`;
  `help` lists a `version` row. `help`/`version` names and `-h`/`-V` shorts
  stay reserved.
- The parser supports `--k v`, `--k=v`, `-o v`, `-ov`, `-o=v`, combined short
  flags, counted `-vvv`, repeatable values, `--no-*`, `--`, and a lone `-`.
  Repeating a non-repeatable option is an error, as are missing required
  options/positionals and unknown options.
- `-h`/`--help` is intercepted anywhere before `--`; `help <command>` also
  prints command help. `help <branch> <sub>` resolves nested paths.
- Validation is compile-time (`static_assert`): `help`, `version`, `-h`, `-V`
  are reserved; command/alias names unique per level; `required` implies a
  value; `counted` and value are exclusive; `negatable` flags cannot take values
  or repeat; positionals must be unique, required-before-optional, with `variadic`
  last; leaf handlers set; no positionals on branching nodes.
- `command.usage` replaces the entire suffix after `Usage: `.
- Help layout comes from `Config::help.layout`: `vertical`, `horizontal`, or
  `auto_`. Width resolution is `max_width` -> `COLUMNS`/`LINES` ->
  platform `terminal_size()` (ioctl/console buffer) -> 80x24 fallback;
  the render helpers accept an explicit width for deterministic tests.
- `args_parser` remains a schema-less utility; `cli` does not use it.

## Rendering layer

- `include/petal/render/` is a concept-based layout engine. A node satisfies
  `renderable` when it provides `measure(const context&) -> size` and
  `render(const context&, std::ostream&)`.
- Core nodes: `text`, `vertical`/`horizontal` (`vstack`/`hstack`), `align`,
  `pad`, `repeat(count, make)`, `box` (single/double_line/rounded/ascii +
  title + padding), `rule` (optional label), `table` (per-column alignment,
  header, borders toggle), `banner` (built-in 5x5 font), and progress
  nodes in `render/progress.hpp` (`progress_bar`, `spinner`,
  `live_region`). Custom nodes only need to satisfy the concept.
- Entry points: `draw(node, out, {.width, .palette, .profile})` and
  `render_to_string(node, opts)`. Color rides on `context::profile`
  (`color_profile` in `output/color.hpp`); `render_options::profile`
  forces a profile, otherwise detection follows NO_COLOR / force-env /
  TERM=dumb / TTY precedence with truecolor→256→16 downgrading.
- Structure and policies are compile-time (`align<alignment::center>`, stack
  types); strings, widths, and themes are runtime data. `repeat` factories must
  be deterministic and const-callable because both `measure` and `render` call
  them.
- `text` wrapping collapses runs of spaces and hard-breaks overlong words.
  `display_width` strips ANSI CSI/OSC sequences, counts East Asian wide /
  emoji as 2 columns and combining / zero-width marks as 0, counts
  grapheme-lite clusters (ZWJ sequences, flag pairs, skin-tone modifiers,
  variation selectors) once, and counts all other code points as 1; tab
  stops expand at width 8 in wrap/fill paths. `bytes_for_width` measures
  display columns (not code points) and skips ANSI sequences.
- Help renders on top of the render core: `output/help.hpp` delegates wrapping
  and width measurement to `render::detail::wrap_text` / `display_width`, so
  help, tables, and boxes agree on CJK/emoji widths. Help keeps its own
  vertical/horizontal option-list layout (it is not a `renderable` node tree),
  but shares the width primitives.

## Code generator

- `tools/petal.cpp` builds the `petal` developer CLI (petal-based:
  `gen` subcommand with `--output`/`--namespace`, `--check` (validate
  only) / `--preview` (print header to stdout, mutually exclusive with
  `-o <file>`), and a required `spec` positional), and
  `tools/petal_gen.cpp` keeps the legacy `petal-gen` wrapper as a shim.
  Both share the core in `tools/gen_action.cpp`
  (`petal_tooling::run_gen`), which reads an `.orchard` CLI spec and emits
  a C++ header. Enabled by `PETAL_BUILD_CODEGEN` (OFF by default); requires
  dotorchard (`ORCHARD_DOT_SOURCE_DIR` or `find_package(orchard-dot CONFIG)`).
- The spec format uses lists of tables: top-level `name`, optional
  `namespace`/`description`/`help`/`version`, and a `commands` list. Each
  command has `name`, optional `description`/`handler`/`usage`/`epilog`/
  `aliases` (list of strings), optional `subcommands` (list of tables, same
  shape, recursive), and optional `options` and `positionals` lists. Option
  keys: `long`, `short`, `description`, `value_name`, `default`,
  `takes_value`, `repeatable`, `counted`, `negatable`, `required`, `hidden`.
- Spec files must start with `@cli`, which selects petal's embedded CLI
  schema through dotorchard's `custom_directive_resolver` hook. The shared
  core loads specs with the single `load()` pipeline (parse, defaults,
  validate), then enforces the `@cli` directive itself so `@no-schema`,
  `@schema`-to-elsewhere, or sibling-schema loads can never generate from
  an unchecked document. Missing directive fails closed
  (`missing_schema`); unknown tags fail with `unresolved_directive`.
- The generator mirrors petal's semantic rules (reserved names incl.
  `help`/`version`/`-h`/`-V`, command/alias uniqueness per level, flag
  combinations, positional ordering, no positionals on branching nodes)
  with source-located diagnostics. Diagnostics are Petal-rendered by
  `tools/diagnostics.hpp` / `tools/diagnostics.cpp` (boxed
  `file:line:col`, snippet, caret, code; load warnings surfaced) while
  the `source_map` stays alive in `run_gen` — keep that lifetime.
- Generated headers contain option/positional/alias/subcommand arrays, a
  `config` struct (with `version` when set), an `app` alias, handler
  declarations, and `namespace::run(argc, argv)`. Handler names default to
  `cmd_<sanitized command>`; a `handler` field overrides. Branching commands
  without an explicit `handler` emit `nullptr`. Namespaces default to
  `<sanitized name>_cli`. Negatable options default to `true` unless `default`
  is set.
- `cmake/PetalCodegen.cmake` provides `petal_add_cli(target SPEC ...)`, which
  runs the generator (`petal gen`, falling back to legacy `petal-gen`),
  adds the header to the target, and adds its directory to the include
  path. `PETAL_INSTALL` installs `petal`, `petal-gen`, and the helper;
  `petal-config.cmake` includes the helper.
- Codegen tests live in `tests/codegen/`; they are skipped when neither
  `petal` nor `petal-gen` is built. Invalid specs are tested through CTest
  `WILL_FAIL` cases
  (duplicate options, positional order, reserved names, alias collisions,
  nested positionals, version command, missing `@cli`, unknown tag).

## Layout

- `include/petal/petal.hpp` — header-only `cli<Config>`: command table,
  validation, aliases/nested/version dispatch, help entry points,
  `exit_ok`/`exit_usage`.
- `include/petal/platform/` — `terminal.hpp` platform seam
  (`terminal_size`, `is_terminal`, `enable_virtual_terminal`,
  `raw_mode`, byte reads); backends `src/platform/terminal_posix.cpp` /
  `terminal_windows.cpp`. No POSIX/Windows APIs outside this seam.
- `include/petal/input/` — `command_spec.hpp` (option/positional/alias/
  subcommand/help types), `command_context.hpp` (parsed values),
  `command_parser.cpp` (schema-aware parser), `args_parser` (standalone
  tokenizer), and `console_input` (platform raw mode via the seam,
  escape-sequence and UTF-8 key decoding).
- `include/petal/output/` — ANSI constants, `color.hpp` (`color` value
  type, `color_profile`, profile-aware emission/detection),
  color/text-modifier enums, `with_text`/`with_style`,
  `print`/`println`, and `help.hpp` (vertical/horizontal help rendering
  on top of render-core width primitives).
- `include/petal/render/` — rendering core: `text`, stacks, alignment,
  padding, repetition, `box`/`rule`/`table`/`banner`, progress nodes
  (`progress.hpp`), themes, and `draw`/`render_to_string` with
  CJK/emoji-aware widths. Color rides on `render::context::profile`
  (set once in `draw()` from the stream or an explicit
  `render_options::profile` override), so nested nodes keep their
  styling through intermediate buffers.
- `include/petal/ui/` — interactive prompts (`line_input` /
  `get_text_input`, `multi_input`, `get_bool_input`, `dialog_index` /
  `handle_key`) layered on `console_input`; constructors accept injected
  `std::istream&`/`std::ostream&`, and piped streams are read line-wise
  instead of returning defaults.
- `examples/cherry_cli_demo.cpp` + `examples/cherry.cli.orchard` (aliases, `container ls` nesting, `version`; CLI generated with `petal gen`),
  `examples/render_demo.cpp`, and `examples/format_demo.cpp` — canonical
  usage. `examples/format_demo.cpp` stays hand-written on purpose: it is
  the in-tree counterpart showing manual constexpr specs.
- `tools/petal.cpp` — the `petal` developer CLI (petal-based; `gen`
  subcommand with `--check`/`--preview`). `tools/gen_action.cpp` —
  shared generator core used by both `petal gen` and the legacy
  `tools/petal_gen.cpp` shim. `tools/diagnostics.hpp`/`.cpp` —
  Petal-rendered codegen diagnostics.
- `cmake/PetalCodegen.cmake` — `petal_add_cli` CMake helper.
- `tests/consumer/`, `tests/consumer-codegen/`,
  `tests/consumer-fetchcontent/`, and `tests/consumer-subdir/` —
  installed-package, FetchContent, and `add_subdirectory` smoke tests.
- `README.md` is the repo front page (install, quickstart, feature
  overview); full user guides live at `https://petal-docs.williamgalvin.me/`
  (external docs site). `CHANGELOG.md` is now in-repo (Keep a Changelog;
  the 2.0.0 breaking-change entry lives there). `AGENTS.md` is the
  in-repo build/agent reference.

## Gotchas

- Public headers are listed explicitly in `src/CMakeLists.txt`. Add any new
  header to the `FILE_SET HEADERS` list or it will not be installed
  (recent additions: `platform/terminal.hpp`, `output/color.hpp`,
  `render/progress.hpp`).
- `include/` is the only include root; include as `<petal/...>`.
- Platform APIs (`<unistd.h>`, `<termios.h>`, `isatty`, Win32 console)
  belong only behind `include/petal/platform/terminal.hpp` and
  `src/platform/`; headers must not reach for OS terminal APIs directly.
  Linux/macOS/Windows (MSVC) are supported and CI-covered, but the first
  Windows/macOS remote CI runs were still pending verification at
  stage 7 — do not claim them proven until observed.
- Styling follows color-profile detection: explicit
  `render_options::profile`, then `NO_COLOR`, force env, `TERM=dumb`,
  non-TTY. Missing escape codes in captured/piped output is expected,
  not a bug.
- Interactive prompts raw-mode need a TTY; piped/file streams passed to
  the injected-stream constructors are read line-wise, falling back to
  the default on EOF/invalid input.
- Generated headers must be regenerated when the spec changes; use
  `petal_add_cli` rather than running `petal gen` (or legacy `petal-gen`)
  by hand in build rules. `petal` and `petal-gen` are only installed when
  `PETAL_BUILD_CODEGEN` was enabled. The checked-in golden
  `tests/codegen/golden/sample.cli.hpp` is generator output and is
  excluded from `clang-format` (formatting it breaks the golden diff);
  `.clang-format` covers touched files only — no repo-wide format check.
- User docs live in the external docs site (`petal-docs.williamgalvin.me`),
  except for the repo front page and the in-repo `CHANGELOG.md` (Keep a
  Changelog; update it for user-facing changes). `AGENTS.md` stays as the
  in-repo agent reference.
