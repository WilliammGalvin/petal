// Demonstrates petal's four formatting option groups side by side:
// (a) help layouts vertical/horizontal/auto, (b) themes plain/dark/custom,
// (c) text styles (fg/bg and modifiers via style), and (d) layout nodes
// (box/rule/table/banner + align/pad/repeat).
#include <array>
#include <iostream>
#include <petal/petal.hpp>
#include <petal/render.hpp>

namespace {

using namespace petal;
namespace r = petal::render;

int cmd_stub(const command_context &) {
  return 0;
}

constexpr std::array<option, 3> demo_options{{
    {.long_name = "output",
     .short_name = 'o',
     .description = "Write results to this file",
     .value_name = "FILE",
     .flags = option_flag::takes_value},
    {.long_name = "verbose",
     .short_name = 'v',
     .description = "Print extra progress detail",
     .flags = option_flag::counted},
    {.long_name = "color",
     .description = "Force colored output",
     .default_value = "true",
     .flags = option_flag::negatable},
}};

struct cli_vertical {
  static constexpr std::string_view name = "demo";
  static constexpr help_style help{.layout = help_layout::vertical,
                                   .max_width = 120};
  static constexpr std::array<command, 1> commands{{
      {.name = "build",
       .description = "Build the project",
       .options = demo_options,
       .handler = &cmd_stub},
  }};
};

struct cli_horizontal {
  static constexpr std::string_view name = "demo";
  static constexpr help_style help{.layout = help_layout::horizontal,
                                   .max_width = 120};
  static constexpr std::array<command, 1> commands{{
      {.name = "build",
       .description = "Build the project",
       .options = demo_options,
       .handler = &cmd_stub},
  }};
};

struct cli_auto {
  static constexpr std::string_view name = "demo";
  static constexpr help_style help{.layout = help_layout::auto_};
  static constexpr std::array<command, 1> commands{{
      {.name = "build",
       .description = "Build the project",
       .options = demo_options,
       .handler = &cmd_stub},
  }};
};

// A constexpr-customized theme: dark with a magenta heading.
inline constexpr r::theme brand_theme{
    r::themes::dark.border,
    style{.fg = color::magenta, .tm = text_modifier::bold},
    r::themes::dark.option, r::themes::dark.description, r::themes::dark.muted};

void section(std::string_view title) {
  r::rule_options opts;
  opts.fill = "=";
  opts.label = std::string(title);
  opts.label_align = r::alignment::left;
  opts.accent = style{};
  opts.width = 0;
  r::draw(r::rule(opts), std::cout, {.width = 60});
}

} // namespace

int main() {
  r::draw(r::banner("FORMAT"), std::cout, {.width = 60});

  section("(a) help layouts");
  std::cout << "--- vertical ---\n";
  cli<cli_vertical>::print_command_help(*cli<cli_vertical>::find("build"),
                                        std::cout);
  std::cout << "--- horizontal ---\n";
  cli<cli_horizontal>::print_command_help(*cli<cli_horizontal>::find("build"),
                                          std::cout);
  std::cout << "--- auto ---\n";
  cli<cli_auto>::print_command_help(*cli<cli_auto>::find("build"), std::cout);

  section("(b) themes");
  r::table_options rows;
  rows.header = true;
  rows.borders = true;
  rows.header_style = style{.tm = text_modifier::bold};
  rows.accent = style{};
  rows.cell_pad = 1;
  const std::vector<std::vector<std::string>> swatches{
      {"theme", "heading"}, {"plain", "none"}, {"brand", "magenta"}};
  std::cout << "-- plain --\n";
  r::draw(r::table(swatches, rows), std::cout,
          {.width = 60, .palette = &r::themes::plain});
  std::cout << "-- custom (brand) --\n";
  r::draw(r::table(swatches, rows), std::cout,
          {.width = 60, .palette = &brand_theme});

  section("(c) text styles");
  std::cout << with_style("red fg", style{.fg = color::red}) << " / "
            << with_style("bright red fg", style{.fg = color::bright_red})
            << " / " << with_style("red bg", style{.bg = color::red}) << " / "
            << with_text("bold", text_modifier::bold) << " / "
            << with_text("underline", text_modifier::underline) << " / "
            << with_text("bold+reverse",
                         text_modifier::bold | text_modifier::reverse)
            << '\n';

  section("(d) layout nodes");
  r::box_options framed;
  framed.borders = r::border_style::single;
  framed.pad = r::padding{.left = 1, .right = 1, .top = 0, .bottom = 0};
  framed.title = "box + rule + table + banner";
  framed.title_align = r::alignment::center;
  framed.accent = style{};
  const auto document = r::box(
      r::vertical(
          r::spacing{1}, r::banner("HI"), r::rule(std::string(1, '-')),
          r::table({{"a", "b"}, {"c", "d"}}, rows),
          r::align<r::alignment::center>(r::text("align / pad / repeat")),
          r::repeat(2,
                    [](std::size_t i) {
                      return r::text("row " + std::to_string(i));
                    })),
      framed);
  r::draw(document, std::cout, {.width = 60});
  return 0;
}
