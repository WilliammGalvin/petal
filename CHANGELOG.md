# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to
[Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

## [2.0.1] - 2027-01-01

Patch release: green CI and release-branch polish. No library API
changes; `SameMajorVersion` consumers pinned to 2.0.0 keep building.

#### Fixed

- **The codegen golden test compared with a nonexistent CMake command.**
  `cmake -E compare_file` does not exist in any CMake version (the
  command is `compare_files`), so the `linux-codegen` CI job failed on
  every CMake 3.x runner while passing on CMake 4+ workstations.
- **The Windows CI job ran without the compiler on PATH.**
  `microsoft/setup-msbuild` adds MSBuild only, not `cl.exe`, so the
  job died before configuring. It now enters the MSVC developer
  environment (`ilammy/msvc-dev-cmd`) first.
- **Render snapshot tests depended on the ambient color environment.**
  With `NO_COLOR` set, decorations such as bold headers are kept by
  design, so the plain-snapshot checks failed on any workstation
  exporting `NO_COLOR`. The test helper now pins a fully-unstyled
  render context instead of auto-detecting.
- **Windows render tests compared mangled literals.** MSVC encodes
  narrow string literals in the system code page unless told otherwise
  (warning C4566), so every `\u`/`\U` escape in the test sources turned
  into code page 1252 bytes and all Unicode width checks failed. The
  project now compiles with `/utf-8` on MSVC, and the README notes the
  flag for consumer builds.
- **Consumer run tests were skipped on Visual Studio generators.**
  Multi-config generators put executables in a per-configuration
  subdirectory, so the run tests could not find binaries the build
  tests had just built. The build step now pins the configuration ctest
  runs, and the run step uses the per-configuration path.

#### Changed

- README docs links now point at the live docs site
  (petal.williamgalvin.me); the previous subdomain had no DNS record.
  The README also now covers the 2.0.0 progress/live-output feature and
  the showcase demos, and public copy drops the em dashes.

## [2.0.0] - 2026-12-10

The version was bumped from 1.1.0 to 2.0.0 for the breaking color API
replacement below. `SameMajorVersion` package versioning means existing
consumers pinned to 1.x fail cleanly at configure time instead of
compiling against an incompatible API.

#### Breaking changes

- **Removed the legacy color API.** The following are gone with no
  compatibility shims:
  - the `petal::color` enum;
  - `style::bright_fg` / `style::bright_bg`;
  - the free `fg()` / `bg()` builder functions;
  - `to_string(color)`;
  - `context::color` (bool) and `render_options::color` (bool).

  Replacements: the `color` value type (`color::default_fg`,
  `color::ansi16(n)`, `color::indexed256(n)`, `color::rgb(r, g, b)`,
  bright colors are ansi16 indices 8–15), the `color_profile` enum
  (`none` / `ansi16` / `ansi256` / `truecolor`) with profile-aware
  truecolor → ansi256 → ansi16 downgrading, `context::profile`, and
  `render_options::profile` (`std::optional<color_profile>`). Build
  styles with `with_style` / `with_text`.

#### Added

- **Color detection:** `TERM=dumb` (and unknown terminals) now suppress
  styling entirely; `NO_COLOR`, `FORCE_COLOR`, and `CLICOLOR_FORCE`
  follow the usual precedence (explicit profile > `NO_COLOR` > force
  env > `TERM=dumb` > non-TTY > `COLORTERM`/`TERM` hints), with an
  injectable environment lookup for tests.
- **Progress and live output:** new `petal/render/progress.hpp` with the
  `progress_bar` and `spinner` render nodes and the stateful
  `live_region` writer (newline-free in-place updates, no-op degrade on
  non-TTY/`TERM=dumb`).
- **Platform layer and Windows support:** new `petal/platform/terminal.hpp`
  seam (`terminal_size`, `is_terminal`, `enable_virtual_terminal`,
  `raw_mode`) with POSIX and Windows (MSVC) backends under
  `src/platform/`; no POSIX APIs outside the seam. Windows is now a
  supported, CI-tested platform, including the `petal-windows-x64.exe`
  prebuilt release asset.
- **Codegen previews and diagnostics:** `petal gen` gained `--check`
  (validate only, write nothing) and `--preview` (print the generated
  header to stdout). Diagnostics are now rendered with Petal's own
  render nodes (boxed `file:line:col`, source snippet, caret underline,
  error code) instead of plain-text output; load warnings are surfaced.
  `petal-gen` remains as a compatibility shim over the same core.
- **Grapheme-aware widths:** ZWJ emoji sequences, regional-indicator
  flag pairs, skin-tone modifiers, and variation selectors count once;
  ANSI stripping covers OSC/APC/DCS as well as CSI; tab stops expand at
  width 8 in wrap/fill paths.

#### Changed

- **Piped stdin for prompts:** `line_input` / `multi_input` /
  `bool_input` now read piped/file streams line-by-line (parsing an
  index or `y|n|yes|no`, falling back to the default on EOF/invalid)
  instead of ignoring piped stdin and returning the default. Stream
  injection via constructors is supported; pure prompt cores are
  unchanged.
- Codegen diagnostics keep the same locations and codes but use the new
  Petal-rendered format; the generated-header comment reads
  "Generated by petal gen".
