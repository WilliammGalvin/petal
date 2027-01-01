# Orchard Full Styling Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Let `.orchard` specs carry their own styling (theme, per-role styles, named app styles, themed errors/version) for Petal 3.0.

**Architecture:** The library already supports themed help (`help_style::palette/profile`, `help_painter`); only the `@cli` schema, the generator model, and the emitter change. The single library change is a new `error` theme role used by usage errors and the version line.

**Tech Stack:** C++23, CMake 3.23+, dotorchard (pinned `d40f7859840002b55b2077b8a7ce59e380495b00`) for spec parsing; no new dependencies.

**Spec:** `docs/superpowers/specs/2027-01-01-orchard-full-styling-design.md` (approved; grammar, merge semantics, and decisions live there and are not repeated below).

## Global Constraints

- Everything generated is `inline constexpr`; styles/themes have static
  storage duration (namespace scope in the generated namespace).
- Invalid input is a source-span diagnostic via the existing
  `diag_code::invalid_schema` pipeline; exit 1; nothing written.
- 3.0.0 is deliberately breaking: no compat shims, no deprecation paths;
  replace goldens and examples rather than preserving old bytes.
- Style names must match `[a-z_][a-z0-9_]*`; duplicates rejected.
- Color grammar exactly: `default`, 16 kebab ansi16 names
  (`black` .. `bright-white`), `#rrggbb`, `rgb(r,g,b)`, `ansi256(n)`.
- Public copy (README, CHANGELOG, generated header comments) carries no
  em dashes; CHANGELOG entries lead with user impact.
- Build/verify mirrors CI: codegen on, warnings-as-errors on:
  `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DPETAL_BUILD_CODEGEN=ON -DORCHARD_DOT_SOURCE_DIR=<pinned dotorchard> -DPETAL_WARNINGS_AS_ERRORS=ON && cmake --build build --parallel && ctest --test-dir build --output-on-failure`

## Review Focus

1. Malformed colors (`#40E0`, `rgb(300,0,0)`, `bright_black` underscore
   form) must produce a span diagnostic, never generated C++ that fails
   to compile. Test: Task 2 step 1 (`invalid_color`, `invalid_rgb`).
2. Merge semantics: a role table that sets only `fg` keeps the base
   modifier; `bold = false` removes it. Test: Task 2 golden spec asserts
   both cases in emitted `app_theme`.
3. Preset fast path: `theme { base = "dark"; }` with no role tables
   emits `.palette = &petal::render::themes::dark` and no `app_theme`.
   Test: Task 2 adds `tests/codegen/preset.cli.orchard` plus a
   preview-based test asserting the generated header contains the
   preset reference.
4. `profile = "none"` forces colors off while decorations stay on (help
   painter's explicit-profile rule). Test: Task 2 golden asserts
   `.profile = petal::color_profile::none`.
5. Themed usage errors and version line must not alter unthemed apps.
   Test: Task 1 asserts existing unthemed output tests pass unchanged
   plus new themed assertions.

---

### Task 1: `error` theme role; themed usage errors and version line

**Files:**
- Modify: `include/petal/render/core.hpp` (theme struct, 4 presets)
- Modify: `include/petal/output/help.hpp` (painter `error()` role)
- Modify: `include/petal/petal.hpp` (`print_version`; the dispatch path
  that writes parser messages to `err`)
- Test: `tests/test_petal.cpp`

**Interfaces:**
- Produces: `render::theme` field `error` (style). Presets: `plain`
  `style{}`, `dark`/`light` `{.fg = color::red}`, `high_contrast`
  `{.fg = color::bright_red, .tm = bold}`. `cli<Config>` paints the
  version line with `palette->muted` and usage errors with
  `palette->error` only when `help_style::palette` is set, reusing
  `detail::painter_for(style, err)`; unthemed output byte-identical.

- [ ] **Step 1: Failing tests in `tests/test_petal.cpp`**

  In `test_version()` and the usage-error test (the one asserting
  `err.str()` contains `"unknown option"`, line ~465): add themed
  variants using a config whose `help.palette` points at a test theme
  with nonzero `muted`/`error` styles and a forced profile
  (`help.profile = color_profile::ansi16`). Assert the version stream
  contains the muted SGR code and `err` contains the red code; keep the
  existing unthemed assertions as the no-change guard.

- [ ] **Step 2: Run, expect FAIL** (theme has no `error` field)

  Run: `cmake --build build --target petal_tests && ./build/tests/petal_tests`
  Expected: compile error "no member named 'error'".

- [ ] **Step 3: Implement the role and the two painted paths**

  Add `style error{}` to `render::theme` and the four presets per the
  Interfaces block; extend `help_painter` with an `error()` role; in
  `petal.hpp`, paint `print_version` and the usage-error output through
  the painter built from `Config`'s `help_style`.

- [ ] **Step 4: Run, expect PASS** (full suite; unthemed tests unchanged)

  Run: `ctest --test-dir build --output-on-failure`
  Expected: all green, including the render/color/progress suites.

- [ ] **Step 5: Commit**

  `git add include/petal/render/core.hpp include/petal/output/help.hpp include/petal/petal.hpp tests/test_petal.cpp`
  `git commit -m "error theme role; themed usage errors and version line"`

### Task 2: `help.theme` block (base, roles, profile) and the style grammar

**Files:**
- Modify: `tools/gen_action.cpp` (schema string, help model, readers,
  validator, emitter)
- Modify: `tests/codegen/sample.cli.orchard`, `tests/codegen/golden/sample.cli.hpp`
  (regenerated)
- Create: `tests/codegen/preset.cli.orchard` (preset-only theme)
- Test: new `tests/codegen/invalid_color.cli.orchard`,
  `invalid_rgb.cli.orchard`, `unknown_preset.cli.orchard`,
  `unknown_role.cli.orchard`, `bad_profile.cli.orchard`
  plus `tests/codegen/CMakeLists.txt` WILL_FAIL entries and a
  `petal_cli_gen_preset_palette` test running
  `$<TARGET_FILE:petal-cli> gen preset.cli.orchard --preview` with
  `PASS_REGULAR_EXPRESSION "palette = &petal::render::themes::dark"`

**Interfaces:**
- Produces (gen_action.cpp internals): `struct style_spec { std::string
  fg, bg; std::optional<bool> bold, dim, italic, underline, blink,
  reverse, hidden, strikethrough, double_underline; }`;
  `std::expected<std::string, diagnostic_text> color_expr(std::string_view
  value, bool is_bg)` returning a `petal::color` expression;
  `std::string emit_style_expr(const style_spec &)` returning a
  `petal::style{...}` initializer; `struct theme_spec { std::string
  base{"plain"}; std::optional<style_spec> border, heading, option,
  description, muted, error; std::string profile{"auto"}; }`.
- Emitted header contract (Task 3 depends on it): role tables merge
  field-wise over the preset named by `base`; any role table present
  means the header gains `inline constexpr petal::render::theme
  app_theme{...}` (merge result) and `.palette = &app_theme`; no role
  tables means `.palette = &petal::render::themes::<base>` and no
  `app_theme`; `profile != "auto"` emits
  `.profile = petal::color_profile::<value>`.

- [ ] **Step 1: Extend `sample.cli.orchard` with the full grammar,
  add `preset.cli.orchard`, and write the five invalid specs**

  The sample gains `theme { base = "dark"; heading { fg = "bright-cyan"; }
  option { fg = "#e6b800"; bold = false; } error { fg = "rgb(220,38,38)"; }
  profile = "truecolor"; }` (heading keeps dark's bold via merge; option
  drops it). `preset.cli.orchard` is a minimal spec whose theme block is
  only `base = "dark"`. Invalid specs each violate exactly one rule (bad
  name `bright_black`, `rgb(300,0,0)`, `base = "solarized"`, role
  `title`, `profile = "wide"`), with WILL_FAIL entries in
  `tests/codegen/CMakeLists.txt` mirroring the existing invalid cases.

- [ ] **Step 2: Run, expect FAIL** (schema rejects `theme`; golden diff
  shows drift; invalid specs wrongly exit 0)

  Run: `./build/tools/petal gen tests/codegen/sample.cli.orchard --check`
  Expected: exit 1, unknown-key diagnostic for `theme`.

- [ ] **Step 3: Implement schema keys, model, grammar, merge, emitter**

  Add the `theme` subtable to the embedded `@cli` schema; parse into
  `theme_spec`; validate through `color_expr` and preset/profile
  whitelists with span diagnostics; merge roles over the preset table;
  emit per the header contract above into the existing `help_style`
  emitter (which gains the two trailing fields).

- [ ] **Step 4: Regenerate the golden and run, expect PASS**

  Run: `./build/tools/petal-gen tests/codegen/sample.cli.orchard
  --output=tests/codegen/golden/sample.cli.hpp --namespace=sample_cli`
  then `ctest --test-dir build --output-on-failure`.
  Expected: golden diff clean (merge and profile cases visible in the
  diff before regenerating), all 5 invalid specs fail generation, the
  preset preview test finds the `themes::dark` reference.

- [ ] **Step 5: Commit**

  `git add tools/gen_action.cpp tests/codegen/`
  `git commit -m "help.theme block: presets, merged roles, profile, color grammar"`

### Task 3: Top-level `styles` list

**Files:**
- Modify: `tools/gen_action.cpp` (schema, model, validator, emitter)
- Modify: `tests/codegen/sample.cli.orchard` + regenerate golden
- Test: new `tests/codegen/duplicate_style.cli.orchard`,
  `invalid_style_name.cli.orchard` + WILL_FAIL entries

**Interfaces:**
- Consumes: Task 2's `style_spec`/`emit_style_expr`.
- Produces: `styles = [{ name = "..."; <style fields> }]` emits
  `inline constexpr petal::style style_<name>{...}` per entry, ordered
  as written, before `struct config`; a style name is rejected unless it
  matches `[a-z_][a-z0-9_]*` and is unique in the list.

- [ ] **Step 1: Extend the sample spec (`success`, `warning` styles) and
  write the two invalid specs** (`name = "9live"`; two `success` entries)

- [ ] **Step 2: Run, expect FAIL** (`--check` exit 1 on unknown key
  `styles`; invalid specs exit 0)

  Run: `./build/tools/petal gen tests/codegen/sample.cli.orchard --check`

- [ ] **Step 3: Implement list parsing, name validation, emission**

  Reuse the command-list reader pattern; validate names against the
  regex and prior entries; emit `style_<name>` symbols.

- [ ] **Step 4: Regenerate golden; run, expect PASS**

  Run: regenerate as in Task 2, then `ctest --test-dir build --output-on-failure`

- [ ] **Step 5: Commit**

  `git add tools/gen_action.cpp tests/codegen/`
  `git commit -m "styles list: named app styles in generated headers"`

### Task 4: Examples restyled; version 3.0.0; docs

**Files:**
- Modify: `examples/{forge,bloom,ark}.cli.orchard` (add `theme` +
  `styles`), regenerate their `.cli.hpp`
- Modify: `examples/{forge,bloom,ark}_demo.cpp` (drop `kDark`/`kLight`,
  color literals; use `style_*` and `app_theme`)
- Modify: `CMakeLists.txt` (VERSION 3.0.0), `CHANGELOG.md`, `README.md`
- Test: the full suite plus the CI example runs

**Interfaces:**
- Consumes: `app_theme` and `style_<name>` symbols from Tasks 2-3.

- [ ] **Step 1: Restyle the three specs and regenerate headers**

  forge: `theme { base = "dark"; }` + `success/warning/error/value`
  styles (the design doc's example). bloom: `base = "light"`. ark:
  `base = "high_contrast"`. Regenerate with `petal gen ... -o ...`.

- [ ] **Step 2: Strip styling boilerplate from the three demos**

  Delete the `kDark`/`kLight` render_options constants and every
  `style{.fg = ...}` literal; reference `app_theme` in `render_options`
  and the generated `style_*` constants. Verify each demo still runs:
  `./build/examples/forge_demo status` (and bloom/ark equivalents).

- [ ] **Step 3: Version, CHANGELOG, README**

  Bump `project(petal VERSION 3.0.0)`. CHANGELOG `[3.0.0]`: Breaking
  (SameMajorVersion consumers on 2.x now fail at configure; themed
  usage errors/version line change output for themed apps) and Added
  (spec-driven styling tiers 1-4, leading with what users can now do).
  README: one bullet under Features for `.orchard` styling with the
  spec example snippet. No em dashes in any of it.

- [ ] **Step 4: Full verification**

  Run: the Global Constraints build/verify command, plus
  `./build/examples/cherry_cli_demo help`.
  Expected: all 46+ tests green, examples run, render snapshots
  unaffected.

- [ ] **Step 5: Commit**

  `git add examples/ CMakeLists.txt CHANGELOG.md README.md`
  `git commit -m "3.0.0: specs carry their own styling; demos drop color literals"`
