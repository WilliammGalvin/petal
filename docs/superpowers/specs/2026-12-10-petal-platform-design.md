# Petal platform design — audit, gap list, and staged plan

- Date: 2026-12-10
- Status: **draft for approval** — no implementation until approved
- Scope: align the existing Petal implementation with the handoff brief
  (compile-time-first configurable rendering, Windows support, CLI/codegen
  dogfooding, CI/docs/packaging) by evolving working code, not rewriting it.

## 1. Intent and why

Petal today is a C++23, mostly header-only, POSIX-only CLI/terminal library
at v1.1.0 with a working `petal`-based codegen CLI. The brief asks for a
broader, cross-platform platform: library/CLI cleanly separated, a
configurable compile-time-first render system with style/theme tokens,
progress/live output, injectable prompts, Petal-rendered codegen
diagnostics, and Linux/macOS/Windows CI. The intent of this design is to
close those gaps in the brief's staged order while reusing everything that
already works and preserving public package/target names.

## 2. Goals, non-goals, anti-goals

**Goals**

1. Two clearly separated parts: link-only library `petal::petal` (no exe,
   no CLI tooling, no dotorchard) and the `petal` executable (argument
   handling, help/version, validation, previews, diagnostics, header
   generation) that dogfoods Petal rendering.
2. Compile-time-first, configurable render system: style/theme tokens,
   layout, borders/glyph sets, progress/live output, prompts, and
   grapheme-aware text widths.
3. Linux, macOS, and Windows via one small platform layer isolating
   terminal size, TTY detection, raw input, and VT enablement.
4. Codegen/CLI disabled by default when consumed as a dependency;
   `find_package(petal CONFIG REQUIRED)`, `add_subdirectory`, and
   FetchContent consumers all supported.
5. Docs at `https://petal-docs.williamgalvin.me/` set up deliberately,
   existing `petal-docs.vercel.app` links preserved or redirected.
6. Test/CI depth matching the brief: negative compilation, golden
   codegen, per-profile snapshots, injected-stream prompts, sanitizers.

**Non-goals**

- No package/target renames (`petal`, `petal::petal`,
  `find_package(petal CONFIG REQUIRED)` stay).
- No library dependency on dotorchard or any third-party code; standard
  library + OS APIs only.
- No legacy-terminal support (no ANSICON-era fallbacks); graceful
  degradation only for modern terminals without color/Unicode.
- No docs-site source in this repo by default (site lives externally);
  only links, redirects, and front-page docs change here.

**Anti-goals (failure even if it “works”)**

- A rewrite that discards the working render/CLI/codegen cores.
- Sprinkling `#ifdef _WIN32` through headers instead of one platform seam.
- Breaking installed-package consumers (`consumer`, `consumer-codegen`).
- A big-bang reformat that buries functional diffs.

## 3. Audit outcome — what already works (reuse as-is)

Verified by three parallel read-only audits (2026-12-10), with runtime
smoke checks of the prebuilt `build/tools/petal` (`help`/`--help`,
`version`/`--version` → `petal 1.1.0`, `gen … -o`, `--namespace`, `-o -`,
invalid-spec diagnostics with `file:line:col`).

**Library / packaging — sound.**

- `petal::petal` alias, C++23, explicit 24-header `FILE_SET HEADERS`
  list matching `include/petal/**` (`src/CMakeLists.txt:1-37`); all 24
  headers pass single-include `-fsyntax-only`.
- `PETAL_BUILD_EXAMPLES/TESTS/INSTALL` default to
  `${PROJECT_IS_TOP_LEVEL}` (`CMakeLists.txt:9-19`) — correct
  embedder behaviour for `add_subdirectory`/FetchContent (Context7,
  `/kitware/cmake`). `PETAL_BUILD_CODEGEN` defaults OFF unconditionally.
- Library never links dotorchard; only `petal_gen_action` links
  `orchard::dot` (`tools/CMakeLists.txt:8`). Zero `orchard` references
  under `include/`/`src/`.
- Install/export: `NAMESPACE petal::`, `SameMajorVersion` version file,
  `PetalCodegen.cmake` shipped, config includes it `OPTIONAL`
  (`CMakeLists.txt:61-101`, `cmake/petal_config.cmake.in:1-6`).
- `petal_add_cli(target SPEC … [OUTPUT] [NAMESPACE])` with generator
  fallback chain target → PATH → `petal_DIR` walk, `add_custom_command`
  (`cmake/PetalCodegen.cmake:5-102`).

**CLI / parser / help — sound.**

- Compile-time `static_assert` validation in `petal.hpp:382-405`;
  schema-aware parser (`src/input/command_parser.cpp`); injectable
  `cli::dispatch(args,out,err)`.
- `tools/petal.cpp:38-81` dogfoods petal itself (`cli<petal_cli>`,
  `version` free); help reuses render-core `wrap_text`/`display_width`
  (`output/help.hpp:65-70`).

**Render core — sound foundation.**

- Concept-based nodes: `text`, `vstack`/`hstack`, `align<A>`, `pad`,
  `repeat`, `box<Style>` + `glyphs_for()`, `rule`, `table`, `banner`;
  `draw()`/`render_to_string()` with `render_options{width,palette,color}`
  (`render/core.hpp:36-458`). Color rides on `context` so styling survives
  intermediate buffers — keep this design.
- Unicode width core: `codepoint_width`, `display_width`,
  `bytes_for_width`, `wrap_text` (`core.hpp:126-405`) covering CJK/emoji/
  combining; tests at `tests/test_render.cpp:66-73`.
- `NO_COLOR` (non-empty) honored; non-TTY streams degrade; programmatic
  force via `render_options::color` (`output/print.hpp:46-65`,
  `core.hpp:433-447`).
- Pure, testable prompt cores: `line_state`, `dialog_index`/`handle_key`,
  console key decoders.
- Codegen: `@cli` fail-closed gate, function-scope `source_map` kept
  alive across diagnostics (`tools/gen_action.cpp:816-854`), semantic
  validator mirroring the `static_assert`s, constexpr header emitter,
  10 `WILL_FAIL` invalid-spec CTests plus behavioral tests.

## 4. Gap list against the brief (prioritized)

| # | Gap | Evidence | Severity |
|---|---|---|---|
| G1 | **No platform layer.** POSIX scattered across 6 headers; duplicated width detection; Windows fails at first `<unistd.h>`. | `render/core.hpp:230-243` vs `output/help.hpp:37-50`; `console_input.hpp:45-313`; README:120 “Windows is not supported” | Blocker for Windows |
| G2 | **Color detection incomplete.** No `TERM=dumb`, `FORCE_COLOR`/`CLICOLOR_FORCE`; `print`/`styled` have no force API; result `static const` cached. | `print.hpp:46-65`; zero `TERM`/`dumb` hits in `include/` | High |
| G3 | **No progress/live output.** Only unused `ansi::clear_line/cursor_*` primitives; `draw()` never flushes. | `output/ansi.hpp:72-85`; `core.hpp:439-451` | High (brief feature) |
| G4 | **Theme system half-wired.** `theme{option,description,muted}` consumed nowhere; help unthemed; `style` cannot express the existing orphaned `fg256`/`fg_rgb`; no color-profile enum or downgrade. | `core.hpp:43-49,53-85`; `help.hpp:421-434`; `ansi.hpp:87-105` | High |
| G5 | **Glyph sets inconsistent.** Box has 4 styles; table hard-codes single-line glyphs, only `borders{bool}` fallback. | `box.hpp:29-52`; `table.hpp:41-43,76-300` | Medium |
| G6 | **Width is per-codepoint.** ZWJ/flag/skin-tone sequences overcount; CSI-only ANSI stripping (no OSC); tab counts 0, never expanded; UTF-8 decoder lacks overlong/surrogate validation. | `core.hpp:126-275` | Medium |
| G7 | **Prompts not injectable.** Hardcoded `std::cout`/`STDIN_FILENO`; piped stdin ignored instead of read; tests must `freopen("/dev/null")`. No `bool_input` test. | `ui/line_input.hpp:177-288`, `ui/multi_input.hpp:29-97`; `tests/test_petal.cpp:706-719,927-941` | High (brief tests) |
| G8 | **CLI previews absent; diagnostics not Petal-rendered.** No `--check`/`--preview` (only `-o -`); orchard `render_all` → plain `cerr`; load warnings dropped; a few errors pinned to whole-doc spans. | `tools/gen_action.cpp:836,854,583,846-848` | High |
| G9 | **`load_model<T>()` unused.** Manual untyped `table` walking (`get_string/get_bool:156-183`). Legacy `petal-gen` second-class: `--help` exits 2, no `=` forms, no version. | `tools/petal_gen.cpp:15-70` | Medium |
| G10 | **CI floors unenforced.** Floating `ubuntu-latest`/`macos-latest`, unversioned compilers, macOS werror OFF; no Windows job; no sanitizers; examples built but never run; no FetchContent consumer test. | `.github/workflows/ci.yml:15-57` | High |
| G11 | **Test depth.** No negative-compilation tests (comments only, `petal.hpp:632-638`); no golden-codegen diff; no per-theme/profile snapshots; no `NO_COLOR`/`bytes_for_width`/emoji-sequence direct tests. | `tests/test_render.cpp`, `tests/codegen/` | Medium |
| G12 | **Docs/format/changelog.** No `.clang-format`; README links still `petal-docs.vercel.app` (lines 11, 82); `petal-docs.williamgalvin.me` appears nowhere and did not resolve on 2026-12-10 fetch; **no `CHANGELOG.md` in repo** — `AGENTS.md:200,221` explicitly forbids recreating it (external), conflicting with the brief | `README.md:11,82,118-120`; `AGENTS.md:31,200,221` | Medium + decision |
| G13 | **Doxygen absent.** Zero `///`/`@brief` in `include/petal/`; 4 headers lack SPDX line. | all headers | Low–medium |
| G14 | Live check: `https://petal-docs.vercel.app` currently serves an unrelated “Petal Metrics” (EEG) site. `.vercel.app` names are first-come and may not be owned by this project — a redirect cannot be assumed. | Exa fetch 2026-12-10 | Decision |

External facts verified during brainstorming: CMake top-level-default
pattern (Context7 `/kitware/cmake`); current GitHub runner labels —
`macos-latest`/`macos-26` arm64, `windows-latest`/`windows-2025-vs2026`
MSVC (Exa, GitHub docs); Windows VT via `SetConsoleMode`
`ENABLE_VIRTUAL_TERMINAL_PROCESSING|DISABLE_NEWLINE_AUTO_RETURN` +
`ENABLE_VIRTUAL_TERMINAL_INPUT`, graceful degrade on
`ERROR_INVALID_PARAMETER` (Exa, Microsoft Learn); color precedence
explicit > `NO_COLOR` > force env > `TERM=dumb` > non-TTY (Exa,
no-color.org / clicolors); Vercel domain redirect or host-scoped
`vercel.json` permanent (308) redirect preserving path (Exa, Vercel docs).

## 5. Approaches considered

**A. Evolutionary, staged reuse (recommended; the brief's order).**
Keep every working core; add the platform seam, profiles, progress,
injection, and diagnostic rendering as additive layers stage by stage,
each stage green by build + `ctest` + demo. Trade-off: longest calendar
time, but every stage ships; public API only grows except where flagged
in §8. This is the brief's explicit instruction (“reuse working code”,
staged execution), so alternatives below are recorded for completeness.

**B. Big-bang rewrite of render + platform.** Cleaner on paper, but
discards verified width/help/codegen behaviour and risks consumer
breakage; contradicts the brief. Rejected.

**C. Minimal patch (Windows stubs + `TERM=dumb` only).** Cheap, but
leaves brief features (progress, previews, Petal diagnostics, injected
prompts, pinned CI) undelivered. Rejected unless scope is cut at approval.

## 6. Design

### 6.1 Library / CLI separation (stage 1 skeleton)

- `petal::petal` stays link-only: `petal.cpp` + `args_parser.cpp` +
  `command_parser.cpp`; no executable, no dotorchard, public headers
  self-contained (single-include syntax check becomes a CI step).
- `petal` executable (`tools/petal.cpp` + `gen_action`) owns parsing,
  help/version, validation, previews, diagnostics, generation. It links
  `petal::petal` + `orchard::dot` only in `petal_gen_action`/exe targets.
- New public headers are added to the explicit `FILE_SET HEADERS` list in
  `src/CMakeLists.txt` (existing gotcha) and any new `.cpp` to the library
  sources; `CXX_EXTENSIONS OFF` also set on the library target itself.

### 6.2 Platform layer (stage 1)

New internal seam, exposed as `petal::platform` detail-level API in
`include/petal/platform/terminal.hpp` (+ `platform_posix` /
`platform_windows` implementation details in `src/platform/`):

- `terminal_size(stream) -> size{width,height}` — POSIX:
  `COLUMNS`/`LINES` → `ioctl(TIOCGWINSZ)` → fallback 80×24 (height newly
  honored); Windows: `GetConsoleScreenBufferInfo`. One implementation
  replaces the duplicated `detected_width()` in `core.hpp`/`help.hpp`.
- `is_terminal(stream)` — POSIX `isatty`; Windows `GetConsoleMode`
  success on the std handle.
- `enable_virtual_terminal(stream)` — Windows `SetConsoleMode` with
  `ENABLE_VIRTUAL_TERMINAL_PROCESSING|DISABLE_NEWLINE_AUTO_RETURN`
  (output) and `ENABLE_VIRTUAL_TERMINAL_INPUT` (input), stepping down
  gracefully on `ERROR_INVALID_PARAMETER`; POSIX no-op. Called lazily by
  color detection / raw mode, never at static-init time.
- `raw_mode` RAII — POSIX `termios` (existing `console_input` logic
  moves behind the seam); Windows: clear
  `ENABLE_LINE_INPUT|ENABLE_ECHO_INPUT|ENABLE_PROCESSED_INPUT` as a
  group via `GetConsoleMode`/`SetConsoleMode`, restore on destruction.
- `read_key`/`read_event` keep existing POSIX decoders; Windows path
  reads console input events and synthesizes the same `key` enum so
  `ui/` code is untouched. UTF-8 output on Windows:
  `SetConsoleOutputCP(CP_UTF8)` attempted once, failure tolerated.

All scattered POSIX touchpoints (`core.hpp`, `help.hpp`, `print.hpp`,
`console_input.hpp`, `line_input.hpp`, `multi_input.hpp`) route through
this seam. No `#ifdef _WIN32` outside `src/platform/` + the seam header.

### 6.3 Color profiles and style/theme tokens (stage 2)

- New `color_profile{none, ansi16, ansi256, truecolor}` in render/output.
  Detection precedence (**platform-aware map, approved 2026-12-10**):
  explicit override (`render_options::profile`, caller force parameter)
  → `NO_COLOR` non-empty ⇒ `none` for color (decorations kept, per
  no-color.org) → `FORCE_COLOR` (`0`=unset/off, `1`⇒≥`ansi16`,
  `2`⇒`ansi256`, `3`⇒`truecolor`) / `CLICOLOR_FORCE≠0` (⇒≥`ansi16`;
  `CLICOLOR=0` disables unless forced) → `TERM=dumb`/`unknown` ⇒ no
  styling at all unless forced → non-TTY ⇒ `none` → profile hint from
  `COLORTERM` (`truecolor`/`24bit`) / `TERM` containing `256color`
  ⇒ `ansi256`, else `ansi16`. `TERM` absent/empty: POSIX ⇒ `none`
  unless forced; **Windows ⇒ `ansi16` when TTY+VT** (`TERM` is normally
  unset there). A forced profile is the `FORCE_COLOR` level if given,
  else the `COLORTERM`/`TERM` hint, minimum `ansi16`. Profile `none`
  suppresses color sequences only (bold/underline etc. survive);
  `TERM=dumb` additionally suppresses decorations.
  Detection reads env through a small injectable seam (function taking an
  env lookup) so tests need no `setenv`; per-stream with short-lived
  caching keyed by stream identity, not one global `static const`.
- **Breaking replacement (approved 2026-12-10: no legacy compatibility
  required).** The `petal::color` enum, `style.bright_fg/bright_bg`,
  free `fg()/bg()` builders, `to_string(color)`, `context.color` (bool),
  and `render_options::color` (bool) are **removed** and replaced by:
  a `color` value type (default / `ansi16` index / `indexed` 256 /
  `rgb` triple, with `constexpr` factories and constants such as
  `color::default_fg`), a leaner `style{fg,bg,tm}` (bright colors are
  just `ansi16` indices 8–15), `with_style`/`with_text` as the builders,
  `context::profile`, and `render_options::profile`
  (`std::optional<color_profile>`). Emission is profile-aware internally
  (downgrade truecolor→256→16→none by `color_profile`), reusing the
  orphaned `ansi::fg256/fg_rgb` primitives. Lands in stage 2 with the
  major version bump in §8.
- `theme` roles fully wired: `border, heading, option, description,
  muted` (+ `error`/`success` for diagnostics, additive). `help_style`
  gains optional palette/profile fields (default: current unthemed
  output byte-identical when unset). Built-in themes
  (`plain/dark/light/high_contrast`) unchanged in values.
- Compile-time-first stance (proposal): structure/policies stay
  type-level (`align<A>`, `box<Style>`, tuple stacks); tokens stay
  `constexpr` values passed by reference — **not** NTTP-template
  parameters — preserving every existing call site. Glyph sets are a
  `border_style`-style enum + `constexpr glyphs_for()`.

### 6.4 Render core extensions (stages 2–3)

- **Tables onto glyph sets:** `table` takes `border_style{glyphs}` like
  `box` (default single-line = today's bytes); `borders{bool}` kept.
  New heavy/double/ascii table glyph sets.
- **Progress / live output:** new `render/progress.hpp`:
  `progress_bar{value,max,width}` as a renderable node, plus a stateful
  `live_region` writer (newline-free updates using existing
  `ansi::clear_line/cursor_*`, hide/show cursor, flush-on-update,
  no-op degrade when non-TTY/`TERM=dumb`) and a `spinner` glyph set
  driven by an injected monotonic clock (tests deterministic).
  `draw()` gains flush discipline note; live writer owns flushing.
- **Unicode hardening (in `core.hpp`, keeping the table-driven design):**
  grapheme-lite clustering for width — ZWJ sequences, regional-indicator
  flag pairs, skin-tone modifiers, variation selectors count once;
  ANSI stripping extended to OSC/APC/DCS in addition to CSI; tab stops
  expanded at width 8 in wrap/fill paths; `decode_utf8_at` gains
  overlong/surrogate/range validation matching `console_input`'s
  stricter decoder (single shared decoder after refactor). Range tables
  remain hand-maintained but get a provenance comment + Unicode version.

### 6.5 Prompts with injected streams (stage 4)

- `line_input`/`multi_input`/`bool_input` gain constructor overloads
  taking `std::istream&`/`std::ostream&` (defaults `std::cin`/`std::cout`
  preserve current call sites). When the stream is a real TTY, raw-mode
  key reading is used; when piped/file streams are injected, line-based
  reading is used (`line_input` reads a line; `multi_input`/`bool_input`
  read a line and parse index/`y|n|yes|no`, falling back to default on
  EOF/invalid) — replacing today's “ignore piped stdin, return default”.
- Pure cores (`line_state`, `dialog_index`/`handle_key`) unchanged.
  Remove the unused `print.hpp` include in `multi_input.hpp`; replace
  `sleep`-poll loop with the seam's blocking read where available.

### 6.6 `petal` CLI, diagnostics, previews (stage 5)

- Dogfood rendering in tools: new `tools/diagnostics.hpp` rendering
  source-located errors as Petal nodes (`box`/`rule`/`table` with theme)
  — `file:line:col`, source snippet, caret underline, error code —
  driven by orchard spans while `source_map` stays alive in `run_gen`
  (existing lifetime is correct; keep it). Orchard `render_all` output
  is replaced as the user-facing format (still exit-code compatible).
  Load warnings from `document->warnings` are surfaced, not dropped;
  diagnostics tightened to the offending value's span where available.
- Previews: `petal gen <spec> --check` validates and exits without
  writing; `petal gen <spec> --preview` prints the generated header to
  stdout (explicit form of today's `-o -`; mutually exclusive with `-o
  <file>`). Exact semantics are a proposal — see open decisions.
- Codegen core: adopt `load_model<T>()` typed extraction if the pinned
  dotorchard exposes it stably (upstream `pipeline.hpp:186` — verify in
  the stage-5 plan); otherwise keep manual walking but route every
  value through span-carrying accessors. Fix generated-header comment
  (“Generated by petal gen”). Decide nesting-cap parity (codegen caps
  depth 8 today; core does not) — proposal: keep cap, document it.
- Legacy `petal-gen`: becomes a thin shim over the same `run_gen` core
  with petal-CLI-compatible parsing (`=`/attached forms, `--help` exits
  0, version). Removal, if any, only at a major version.

### 6.7 CMake and packaging (stages 1, 5)

- Preserve all current defaults/targets; add `CXX_EXTENSIONS OFF` to the
  library target; optional `PETAL_SANITIZERS` (OFF default) adding
  ASan/UBSan options for GNU/Clang builds.
- `petal_add_cli` unchanged in signature; installed-package path gains
  the same generator discovery it has today.
- Consumer coverage: add FetchContent and `add_subdirectory` consumer
  tests (configure+build subprojects via CTest), alongside existing
  installed-prefix `consumer`/`consumer-codegen` CI smokes.

### 6.8 Tests (alongside each stage, run via CTest)

- Width: grapheme cases (ZWJ emoji, flags, skin tones, VS16), OSC
  sequences, tab expansion, `bytes_for_width` direct tests, invalid
  UTF-8; existing ANSI/CJK/combining cases retained.
- Snapshots: exact-string renders under `none/ansi16/ansi256/truecolor`
  profiles and each built-in theme (today: `plain` only).
- Negative compilation: `try_compile` WILL_FAIL TUs for the documented
  invalid configs (replacing comment-only cases in `petal.hpp:632-638`,
  `command_spec.hpp:146-159`).
- Prompts: injected `istringstream`/`ostringstream` tests incl. piped
  fallback and `bool_input`; remove `/dev/null` fd tricks.
- Codegen: golden-file diff of `sample.cli.hpp` (checked-in golden),
  invalid-spec `WILL_FAIL` set retained, new `--check`/`--preview`
  cases, Petal-rendered diagnostic snapshot.
- Color detection: env-seam unit tests for the full precedence chain.

### 6.9 CI, release, formatting, docs (stages 6–7)

- **CI matrix (pinned labels, per current GitHub docs):** Linux
  `ubuntu-24.04` GCC 13+ and Clang 17+ (`-Werror` ON, compiler versions
  printed); macOS `macos-26` (arm64, AppleClang 16+, werror ON — today
  OFF); Windows `windows-2025-vs2026` (MSVC, `/WX`); Linux Clang
  sanitizer job (ASan+UBSan, `PETAL_SANITIZERS=ON`); codegen job with
  dotorchard pinned SHA as today. Every job: build → `ctest` → install →
  consumer smokes → **run examples** (`render_demo`, `format_demo`
  headless-safe; `cherry_cli_demo help` in codegen job). Single-include
  header self-containment check.
- **Release:** add Windows asset (`petal-windows-x64.exe`) beside
  Linux/macOS; keep version smoke check; checksums optional (decision).
- **Formatting:** add `.clang-format` reflecting current style
  (2-space, 80-col-ish as observed); apply to touched files per stage,
  with a repo-wide format only if approved (avoid big-bang diff);
  CI `--dry-run` check after the sweep decision.
- **Docs domain:** set up `petal-docs.williamgalvin.me` on the docs
  project (custom domain; apex-vs-subdomain DNS per Vercel guidance —
  subdomain via CNAME). Then: if `petal-docs.vercel.app` is owned by
  this project, add a host-scoped permanent (308) redirect preserving
  path (`vercel.json` `has: host` rule or dashboard domain redirect);
  if it is **not** owned (live fetch shows an unrelated site), simply
  replace README links and note the breakage. Either way README links
  move to the new domain; verify with `curl -I` on a nested path.
- **Final docs:** README requirements line gains Windows/MSVC;
  `AGENTS.md` updated (platform layer, new stages, gotchas);
  `CHANGELOG.md` handling per decision in §9.

## 7. Staged execution order (brief order, each stage gated)

| Stage | Content | Gate |
|---|---|---|
| 0 | This audit + gap list + spec | **Your approval** |
| 1 | Verified skeleton: platform seam (POSIX now, Windows impl), lib/CLI split intact, duplicated width merged; `ctest` + demos green | build+ctest |
| 2 | Style/render core: profiles, detection precedence, theme wiring incl. help, grapheme width, glyph unification groundwork | build+ctest, snapshots |
| 3 | Tables on glyph sets; progress/live output | build+ctest |
| 4 | Prompts: stream injection + piped fallback | build+ctest, injected tests |
| 5 | Codegen/CMake: `--check`/`--preview`, Petal diagnostics, `load_model`, golden tests, negative-compile tests, FetchContent consumers | build+ctest, consumers |
| 6 | Windows support complete; CI matrix + sanitizers + examples run; release asset | all CI jobs green |
| 7 | Docs/packaging/format: `.clang-format`, README/AGENTS, domain setup + redirect, changelog entry | curl checks, CI |
| 8 | Final verification pass (documented commands below) + summary | evidence report |

## 8. Compatibility

- Unchanged: project/target/package names, `petal::petal`,
  `find_package(petal CONFIG REQUIRED)`, `petal_add_cli` signature,
  generated-header shape, CLI spellings (`help`, `version`, `gen -o`,
  `--namespace`).
- **Breaking (approved):** the legacy color APIs listed in §6.3 are
  replaced outright — no shims, no deprecation cycle. This ships as a
  **major version bump (1.1.0 → 2.0.0)** in stage 2 (`project(VERSION …)`
  + `SameMajorVersion` already rejects cross-major consumers cleanly);
  migration notes go in `CHANGELOG.md`.
- Additive: platform seam, `color_profile` + new `color` value type,
  progress nodes, prompt stream constructors, `--check`/`--preview`,
  table `border_style` param, theme roles, sanitizer CMake option.
- Behaviour changes to flag in `CHANGELOG.md` “Unreleased”: `TERM=dumb`
  now suppresses color; grapheme width changes byte output for
  ZWJ/flag/modifier text; piped stdin now read by prompts instead of
  returning defaults; codegen diagnostics re-rendered (same locations/
  codes, new format); generated-header comment text.
- Legacy-terminal users: none supported before or after; degradation is
  “plain text, correct widths” on modern terminals lacking color/Unicode.

## 9. Open decisions for approval (builder-check “theirs” pile)

1. **CHANGELOG location.** Brief says note compatibility changes in
   `CHANGELOG.md`; `AGENTS.md` currently forbids an in-repo changelog
   (external). Proposal: create in-repo `CHANGELOG.md` from this work
   onward and update `AGENTS.md` accordingly. Approve or keep external?
2. **Docs domain ownership.** Is `petal-docs.vercel.app` this project's
   (redirect possible) or someone else's (links simply replaced)?
   Who owns the external docs site repo/Vercel project for the
   `williamgalvin.me` setup — is that in scope here or a manual step?
3. **Preview semantics.** `--preview` = print header to stdout
   (proposal) vs render a spec summary (box/table) before writing, vs
   both (`--preview` summary + `-o -` header)?
4. **Legacy `petal-gen`.** Keep as compatibility shim (proposal), or
   schedule removal at next major?
5. **Formatting sweep.** Touched-files-only (proposal) vs one repo-wide
   `.clang-format` pass in stage 7?
6. ~~**Tokens compile-time level.**~~ **Resolved by builder check +
   approval (2026-12-10):** legacy color APIs are replaced outright
   (breaking, major bump — §6.3/§8); tokens remain `constexpr` values,
   not NTTP types. Env→profile mapping is the platform-aware map in
   §6.3. No further questions from the builder check.

Builder-discretion items (settled in the plan, not blocking approval):
exact glyph sets for table variants/spinners, sanitizer flag spelling
per compiler, runner label pinning details, diagnostic box layout.

## 10. Verification plan

Per stage and at the end, using the project's documented commands:

```sh
cmake -S . -B build -DPETAL_BUILD_CODEGEN=ON -DORCHARD_DOT_SOURCE_DIR=../dotorchard
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/examples/cherry_cli_demo help
```

Plus: consumer modes (`tests/consumer`, `tests/consumer-codegen`,
new FetchContent/add_subdirectory tests), examples executed in CI,
`petal help/--help`, `petal version/--version`,
`petal gen <spec> -o <out.hpp>` smoke, domain `curl -I` checks, and a
real-TTY `init`/prompts exercise when UI code changes land. Each stage
reports commands run and observed output before proceeding.

## 11. Risks

- Windows console quirks (codepage, VT availability on old hosts,
  `ReadConsoleInput` event shapes) — mitigated by graceful-degrade
  design and a dedicated CI job; raw-mode prompts are the riskiest part.
- Grapheme-width edge cases diverging from terminal renderers —
  mitigated by conservative clustering (only well-known sequences) and
  snapshot tests.
- `load_model<T>()` instability in pinned dotorchard — stage 5 verifies
  first; manual span-carrying fallback already designed.
- Docs-domain ownership surprise (G14) — decision 2 gates stage 7.
- Scope creep across 8 stages — mitigated by per-stage build+`ctest`
  gates and this spec's non-goals.
