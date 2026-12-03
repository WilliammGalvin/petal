# Changelog

## 1.0.0 - 2026-12-03

First stable release.

### Added

- Spec-driven CLI: `option`/`positional` specs, `command_context` with
  `flag`/`count`/`value`/`values`/`value_as<T>`/`positionals`/`raw`,
  schema-aware parsing (`--k v`, `--k=v`, `-o v`, `-ov`, `-o=v`, combined
  short flags, counted `-vvv`, repeatable values, `--no-*`, `--`, lone `-`),
  and compile-time validation.
- Help layouts: `vertical`, `horizontal`, and `auto` via
  `Config::help.layout`, with width resolution from `max_width`, `COLUMNS`,
  `ioctl(TIOCGWINSZ)`, falling back to 80.
- Render core (`petal/render.hpp`): concept-based layout engine with `text`,
  `vertical`/`horizontal` (`vstack`/`hstack`), `align`, `pad`,
  `repeat(count, make)`, themes, and `draw` / `render_to_string`.
- `petal-gen` code generator: builds C++ CLI headers from `.orchard` specs,
  with `petal_add_cli` CMake helper and installed codegen support.
- Installed CMake package (`find_package(petal CONFIG REQUIRED)`),
  `SameMajorVersion` (1.x) compatibility, `SOVERSION` set to the major
  version, and installed `LICENSE` + `README` docs.
- Zero core dependencies: only the C++ standard library and POSIX.

## 0.2.0 - 2026-11-30

### Added

- Spec-driven CLI: `option`/`positional` specs, `command_context`, schema-aware
  parsing, typed `value_as<T>()`, and compile-time validation.
- Generated help with vertical, horizontal, and automatic layouts.
- Concept-based rendering core (`petal/render.hpp`): `text`, `vertical`,
  `horizontal`, `align`, `pad`, `repeat`, themes, and `draw` /
  `render_to_string`.
- `petal-gen`: generates C++ CLI headers from `.orchard` specs.
- `petal_add_cli` CMake helper and installed codegen support.
- Render and codegen examples, tests, and fixtures.
- GitHub Actions CI for Linux GCC/Clang, macOS AppleClang, and a codegen job.
- Installed-consumer smoke tests for both the library and the generator.

### Changed

- Handlers now receive `const command_context&` instead of an `args_view`.
- Package compatibility is now `SameMinorVersion` while pre-1.0.

### Fixed

- `args_parser` no longer hangs and now terminates parsing correctly.
- Command/option validation scans all commands.
- Bright foreground styling uses the correct `style` field.
- Text modifiers can be combined (for example bold + underline).
- `multi_input` falls back to the starting index on non-TTY stdin.

## 0.1.0 - 2026-11-30

Initial prototype: CLI command dispatch, ANSI styling, console input, and
interactive prompts.
