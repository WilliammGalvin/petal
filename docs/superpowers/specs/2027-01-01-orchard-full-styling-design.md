# Full styling in `.orchard` specs (Petal 3.0) - design

Status: APPROVED 2027-01-01; decisions recorded at the end. Nothing is
implemented yet.

## Intent

Let a `.orchard` spec carry its own styling so a generated CLI is
self-contained: themed `help`/`version` output without touching the
generated header, and a shared palette the `.cpp` handlers can reuse
instead of hand-writing `style{...}` constants. Today the theme choice
lives in the demo `.cpp` files (`const r::render_options
kDark{.palette = &r::themes::dark};` plus a dozen
`style{.fg = color::cyan, .tm = text_modifier::bold}` literals), and
regenerating a header discards any styling added to it by hand.

## Files and APIs reviewed

- `tools/gen_action.cpp` / `.hpp`: spec model, the embedded `@cli`
  schema (help block currently accepts only `layout`, `max_width`,
  `indent`, `column_gap`, `show_defaults`), and the header emitter.
- `examples/{forge,bloom,ark,cherry}.cli.orchard` and the checked-in
  generated headers (`forge.cli.hpp` shown above in the repo): the
  `help{}` block maps 1:1 to `petal::help_style` minus its last two
  fields.
- `include/petal/input/command_spec.hpp`: `help_style` already has
  `const render::theme *palette` and
  `std::optional<color_profile> profile`.
- `include/petal/output/help.hpp`: `help_painter` applies theme roles
  (heading, option, description, muted) to help text; a null palette
  keeps help byte-identical to the unthemed output, and painted spans
  never disturb width math.
- `include/petal/render/core.hpp`: `render::theme{border, heading,
  option, description, muted}` and presets `themes::plain/dark/light/
  high_contrast`.
- `include/petal/output/color.hpp`: `style{fg, bg, tm}`, `color`
  (16 named ansi16 constants, `rgb(r,g,b)`, `indexed256(n)`,
  `default_fg`/`default_bg`).
- `include/petal/output/text.hpp`: `text_modifier` bitmask (bold, dim,
  italic, underline, blink, reverse, hidden, strikethrough,
  double_underline).
- `examples/forge_demo.cpp`, `bloom_demo.cpp`: the handler-side
  boilerplate this proposal removes.
- `src/input/command_parser.cpp`, `petal.hpp` `print_version`: usage
  errors and the version line print unstyled today (relevant only to
  the optional phase 2).

The important consequence: the core scope requires **zero library
changes**. `help_style`, the painter, and the theme type already exist
and are CI-tested; only the schema, the generator model, and the
emitter move.

## Proposed scope

Three tiers, each independently useful:

1. **Preset theme selection.** `help { theme { base = "dark"; } }`
   emits `.palette = &petal::render::themes::dark` into the generated
   `help_style`. One line of spec, themed help, no new symbols in the
   header.
2. **Custom theme.** The same `theme {}` block accepts per-role style
   tables that merge over an optional `base` preset. The generator
   emits one `inline constexpr petal::render::theme app_theme{...}` at
   namespace scope and points `.palette` at it.
3. **Named app styles.** A top-level `styles = [...]` list maps style
   names to `inline constexpr petal::style style_<name>{...}` so
   handlers stop repeating color literals. The theme is the contract;
   named styles are the vocabulary handlers use to honor it.
4. **Themed errors and version line.** `render::theme` gains an
   `error` role; usage errors paint through it and the `version` line
   paints through `muted`. This is the only library change in the
   styling scope, so a themed CLI is consistent everywhere it prints.

Explicit non-goals (recorded so 3.0 discussions can point here):

- No per-command or per-option styling overrides; one theme per app.
- No declared output templates (tables, boxes, banners) in the spec:
  the generator cannot know handler data shape, and a layout
  mini-language would fight the render core. Handlers keep layout;
  the spec carries the palette.
- No raw ANSI escape passthrough and no `no_*` modifier resets
  (meaningful mid-stream, not in configuration).
- No runtime style interpolation (env expansion, conditionals).

## Approaches considered

**A. Preset themes only** (`theme = "dark"` as a string). Smallest
possible change, but users who want one different color fall back to
hand-editing generated headers, which regeneration discards: the
exact failure mode this feature exists to remove.

**B. Preset-or-custom theme plus named styles (recommended).** Tier 1
+ 2 + 3 above. The spec becomes the single source of styling truth;
handlers reference generated constants. Cost: a color/modifier string
grammar to validate and document, and roughly 200-300 lines of
generator code.

**C. Per-command output templates** (spec declares "render this
command's output as a table with these columns"). Rejected: it would
couple display to data the generator does not have, invent a parallel
layout language, and duplicate what `render::table` already does well
in C++. The boilerplate that hurts is color repetition, not layout
code.

## Proposed `.orchard` syntax

forge, restyled entirely from the spec (compare with the current
`forge.cli.orchard`, which has only the `help { layout }` line):

```orchard
@cli
name = "forge";
description = "Deployment pipelines for busy teams";
version = "3.0.0";

help {
  layout = "vertical";
  theme {
    base = "dark";
    heading { fg = "bright-cyan"; }
    border { fg = "bright-black"; }
    profile = "auto";
  }
}

styles = [
  { name = "success"; fg = "green"; bold = true; },
  { name = "warning"; fg = "yellow"; },
  { name = "error";   fg = "red"; bold = true; },
  { name = "value";  fg = "cyan"; },
];
```

Grammar pieces:

- **`theme {}`** (inside `help`): all keys optional.
  - `base = "plain" | "dark" | "light" | "high_contrast"`: starting
    theme; defaults to `plain` when omitted.
  - `heading {}`, `option {}`, `description {}`, `muted {}`, `border {}`,
    and `error {}`: role style tables. **Merge semantics:** each present
    field (a color, or a modifier bool) replaces that field of the
    base; omitted fields inherit. `bold = false` explicitly removes a
    base modifier. No removal gap exists because every field is
    either inherited, set true, or set false.
  - `profile = "auto" | "none" | "ansi16" | "ansi256" | "truecolor"`:
    maps to `help_style::profile`; `auto` (the default) omits the
    field so detection (NO_COLOR, force env, TTY) applies as today.
- **Style tables** (roles and `styles` entries share the grammar):
  - Colors: `"default"`, the 16 ansi16 names (`"black"` ...
    `"bright-white"`, kebab-case), `"#40E0D0"` hex, `"rgb(64,224,208)"`,
    or `"ansi256(81)"`. `fg` and `bg` accept the same vocabulary;
    `"default"` resolves to `color::default_fg` for `fg` and
    `default_bg` for `bg`.
  - Modifiers: individual optional bools `bold`, `dim`, `italic`,
    `underline`, `blink`, `reverse`, `hidden`, `strikethrough`,
    `double_underline`. Unset means inherit (roles) or no modifier
    (`styles` entries).
- **`styles = [...]`** (top-level list, like `commands`): each entry
  has `name` (must be a valid C++ identifier, unique across the list)
  plus any style-table fields.

## Generated C++ mapping

For the spec above, `petal gen` emits (additions only; everything
else in `forge.cli.hpp` is unchanged):

```cpp
namespace forge_cli {

inline constexpr petal::render::theme app_theme{
    .border      = petal::style{.fg = petal::color::bright_black},
    .heading     = petal::style{.fg = petal::color::bright_cyan,
                                .tm = petal::text_modifier::bold},
    .option      = petal::style{.fg = petal::color::yellow},
    .description = petal::style{},
    .muted       = petal::style{.fg = petal::color::bright_black},
    .error       = petal::style{.fg = petal::color::red},
};

inline constexpr petal::style style_success{
    .fg = petal::color::green, .tm = petal::text_modifier::bold};
inline constexpr petal::style style_warning{.fg = petal::color::yellow};
inline constexpr petal::style style_error{
    .fg = petal::color::red, .tm = petal::text_modifier::bold};
inline constexpr petal::style style_value{.fg = petal::color::cyan};

struct config {
  // ... name, version, commands exactly as today ...
  static constexpr petal::help_style help{
      .layout = petal::help_layout::vertical,
      .max_width = 0,
      .indent = 2,
      .column_gap = 2,
      .show_defaults = true,
      .palette = &app_theme,
      // .profile omitted: spec said "auto"
  };
};

} // namespace forge_cli
```

The `heading` merge illustrates the semantics: base `dark` has
`heading = {cyan, bold}`; the spec sets only `fg = "bright-cyan"`, so
the emitted role keeps the base `bold` and swaps the color.

Preset-only fast path: `theme { base = "dark"; }` with no role tables
emits **no `app_theme`** and no new symbols at all, just
`.palette = &petal::render::themes::dark` inside `help_style`. A
header generated today stays byte-identical unless the spec opts in.

## Handler boilerplate: before and after

Today (`forge_demo.cpp`, one of four demos):

```cpp
const r::render_options kDark{.palette = &r::themes::dark};   // hand-rolled, per file
...
r::table_options head;
head.header_style = style{.fg = color::cyan, .tm = text_modifier::bold};
head.accent = style{.fg = color::cyan};
...
println("dry run — nothing was applied", style{.fg = color::yellow});
...
style{.fg = l.error ? color::red : color::green, ...}
```

After (colors live in the spec; the handler names them):

```cpp
int forge_cli::cmd_deploy(const petal::command_context &ctx) {
  petal::render::draw(node, out, {.palette = &app_theme});
  petal::println("dry run: nothing was applied", style_warning);
  petal::println(ctx.value("tag"), style_value);
}
```

No literal colors remain in the `.cpp`; changing the app's palette is
a spec edit plus `petal gen`, not four source files.

## Defaults, conflicts, and invalid input

- **Omitted everything**: no `theme`, no `styles` keys exist,
  `palette` stays `nullptr`, `profile` stays `nullopt`, no new symbols
  are emitted. Help, usage errors, and the version line print unthemed
  (the `help_painter` no-op path). Specs without styling keys keep
  compiling unchanged, since the additions are optional keys.
- **Empty or partial `theme {}`**: `theme {}` with no keys is valid
  and equals `base = "plain"` (still opts in to a palette pointer, so
  help output remains plain but future role defaults apply). Role
  tables left out inherit the base wholesale.
- **Invalid `base` name, unknown role key, unknown color name,
  malformed hex, out-of-range `ansi256` index, bad `profile` value,
  duplicate or non-identifier `styles` name**: each is a
  generation-time diagnostic with source span, rendered through the
  existing Petal diagnostic pipeline (`diag_code::invalid_schema`
  family, boxed `file:line:col` with caret), exit code 1, nothing
  written. `--check` validates styling with no output, same as the
  rest of the spec.
- **Conflicting settings within a style table**: orchard tables
  already reject duplicate keys, so `bold = true` and
  `bold = false` cannot coexist. The only cross-key conflicts are
  schema-level (`theme` as a string vs. table, or `styles` entries
  missing `name`), and the schema rejects both shapes up front.
- **Identifier collisions**: `app_theme` and `style_<name>` join the
  generated-symbol namespace alongside `cmd_*`, `*_options`, `config`,
  `app`, `run`. The generator rejects a `styles` name that would
  collide with any name it already emitted for the spec.

## Implementation surface (for the follow-up plan; not done now)

- `tools/gen_action.cpp`: extend the embedded schema (`help.theme`
  subtable, top-level `styles` list), add spec structs and readers,
  validate per the rules above, emit `app_theme`, `style_*`, and the
  two extra `help_style` fields.
- `tests/codegen`: extend the golden spec with theme + styles; new
  invalid cases (`invalid_color`, `unknown_preset`, `unknown_role`,
  `duplicate_style_name`, `bad_profile`) as WILL_FAIL entries.
- `examples`: restyle forge/bloom/ark from their specs; delete the
  `kDark`/`kLight` render_options and color literals from the demos
  so the before/after is visible in the repo.
- Docs site + README feature bullet; CHANGELOG entry.
- Library changes: `render::theme` gains the `error` role with
  defaults in all four presets (`red`; `bright_red` + bold in
  `high_contrast`), `print_version` paints through `muted`, and the
  usage-error path (`command_parser` messages surfaced by `cli`) paints
  through `error`. Unthemed apps see no output change; the version
  bump to 3.0.0 is the deliberate breaking vehicle.

## Decisions (approved 2027-01-01)

1. **Scope**: approach B, all four tiers including named styles.
2. **Role semantics**: field-level merge over `base` (explicit
   `false` removes an inherited modifier).
3. **Color grammar**: named ansi16 + `#rrggbb` + `rgb(r,g,b)` +
   `ansi256(n)`, with `"default"` for `default_fg`/`default_bg`.
4. **Error role**: in scope for 3.0 (themed usage errors and version
   line).
5. **Version vehicle**: 3.0.0, deliberately breaking.
   `SameMajorVersion` consumers pinned to 2.x fail cleanly at
   configure time. The implementation plans optimize for brevity
   rather than preserving legacy behavior: no compat shims, no
   deprecation paths, examples and goldens are replaced rather than
   preserved, and no effort is spent keeping generated output
   byte-identical for specs that opt into styling.
