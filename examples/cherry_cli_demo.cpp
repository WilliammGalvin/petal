#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <optional>
#include <petal/output/print.hpp>
#include <petal/petal.hpp>
#include <petal/render.hpp>
#include <petal/ui/bool_input.hpp>
#include <petal/ui/line_input.hpp>
#include <petal/ui/multi_input.hpp>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "cherry.cli.hpp"

namespace {

using namespace petal;

std::optional<color> parse_color(std::string_view name) {
  static constexpr std::array<std::pair<std::string_view, color>, 8> colors{{
      {"black", color::black},
      {"red", color::red},
      {"green", color::green},
      {"yellow", color::yellow},
      {"blue", color::blue},
      {"magenta", color::magenta},
      {"cyan", color::cyan},
      {"white", color::white},
  }};

  for (const auto &[label, value] : colors) {
    if (name == label)
      return value;
  }

  return std::nullopt;
}

void uppercase(std::string &text) {
  for (char &ch : text)
    ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
}

struct swatch {
  std::string_view name;
  color c;
};

} // namespace

namespace cherry_cli {

using namespace petal;
namespace r = petal::render;

int cmd_echo(const command_context &ctx) {
  const bool number = ctx.flag("number");
  const bool upper = ctx.flag("upper");
  const auto args = ctx.positionals();

  std::vector<std::string> lines;
  lines.reserve(args.size());
  for (std::string_view arg : args) {
    std::string text{arg};
    if (upper)
      uppercase(text);
    lines.push_back(std::move(text));
  }

  r::box_options frame;
  frame.borders = r::border_style::rounded;
  frame.title = "echo (" + std::to_string(lines.size()) +
                (lines.size() == 1 ? " arg)" : " args)");
  frame.title_align = r::alignment::left;
  frame.accent = style{.fg = color::yellow};
  frame.pad = r::padding{.left = 1, .right = 1, .top = 0, .bottom = 0};

  if (number) {
    r::table_options grid;
    grid.header = true;
    grid.borders = false;
    grid.header_style = style{.tm = text_modifier::bold};
    std::vector<std::vector<std::string>> rows{{"#", "argument"}};
    for (std::size_t i = 0; i < lines.size(); ++i)
      rows.push_back({std::to_string(i), lines[i]});
    r::draw(r::box(r::table(rows, grid), frame), std::cout, {});
  } else {
    r::draw(r::box(r::repeat(lines.size(),
                             [&](std::size_t i) { return r::text(lines[i]); }),
                   frame),
            std::cout, {});
  }

  return 0;
}

int cmd_greet(const command_context &ctx) {
  const std::optional<std::string_view> color_name = ctx.value("color");
  const std::optional<color> parsed = parse_color(color_name.value_or(""));
  if (!parsed) {
    std::cerr << "cherry: unknown colour '" << color_name.value_or("") << "'\n";
    return exit_usage;
  }

  const bool shout = ctx.flag("shout");
  const bool styled = ctx.flag("style");

  for (std::string_view name : ctx.positionals()) {
    std::string text{name};
    if (shout)
      uppercase(text);

    std::cout << "Hello, ";
    if (styled) {
      const color bright =
          color::ansi16(static_cast<std::uint8_t>(parsed->index + 8));
      std::cout << with_style(text,
                              style{.fg = bright, .tm = text_modifier::bold});
    } else
      std::cout << text;

    std::cout << "!\n";
  }

  return 0;
}

int cmd_colors(const command_context &) {
  static constexpr std::array<swatch, 8> swatches{{
      {"black", color::black},
      {"red", color::red},
      {"green", color::green},
      {"yellow", color::yellow},
      {"blue", color::blue},
      {"magenta", color::magenta},
      {"cyan", color::cyan},
      {"white", color::white},
  }};

  r::draw(r::banner("COLORS"), std::cout, {});

  r::rule_options swatch_rule;
  swatch_rule.label = "swatches";
  swatch_rule.label_align = r::alignment::center;
  swatch_rule.accent = style{.fg = color::cyan};
  r::draw(r::rule(swatch_rule), std::cout, {});

  auto row = [&](std::size_t i) {
    const auto &[label, c] = swatches[i];
    std::string name{label};
    name.append(9 - label.size(), ' ');
    const color bright = color::ansi16(static_cast<std::uint8_t>(c.index + 8));
    return r::horizontal(r::spacing{2}, r::text(name),
                         r::text("normal", style{.fg = c}),
                         r::text("bright", style{.fg = bright}),
                         r::text("  bg  ", style{.bg = c}),
                         r::text("  bright bg  ", style{.bg = bright}));
  };
  r::draw(r::repeat(swatches.size(), row), std::cout, {});

  r::rule_options mod_rule;
  mod_rule.label = "modifiers";
  mod_rule.label_align = r::alignment::center;
  mod_rule.accent = style{.fg = color::cyan};
  r::draw(r::rule(mod_rule), std::cout, {});

  std::cout << with_text("bold", text_modifier::bold) << ' '
            << with_text("dim", text_modifier::dim) << ' '
            << with_text("italic", text_modifier::italic) << ' '
            << with_text("underline", text_modifier::underline) << ' '
            << with_text("reverse", text_modifier::reverse) << ' '
            << with_text("strikethrough", text_modifier::strikethrough) << ' '
            << with_text("bold+underline",
                         text_modifier::bold | text_modifier::underline)
            << '\n';
  return 0;
}

int cmd_init(const command_context &) {
  static constexpr std::array<std::string_view, 3> levels{"debug", "info",
                                                          "warn"};

  println("Project setup", style{.fg = color::cyan, .tm = text_modifier::bold});

  multi_input level_prompt{"Log level?", levels, /*starting_idx=*/1};
  const std::size_t level = level_prompt.get_choice();
  const std::string name = get_text_input("Project name?", "my-app");
  const bool git = get_bool_input("Initialise a git repository?", true);

  r::box_options summary;
  summary.borders = r::border_style::rounded;
  summary.title = name.empty() ? "project" : name;
  summary.title_align = r::alignment::center;
  summary.accent = style{.fg = color::cyan};
  r::draw(
      r::box(r::vertical(
                 r::horizontal(r::text("name      : "),
                               r::text(name, style{.fg = color::green,
                                                   .tm = text_modifier::bold})),
                 r::horizontal(r::text("log level : "),
                               r::text(std::string{levels[level]},
                                       style{.fg = color::green})),
                 r::horizontal(
                     r::text("git       : "),
                     r::text(git ? "yes" : "no",
                             style{.fg = git ? color::green : color::yellow}))),
             summary),
      std::cout, {});
  return 0;
}

int cmd_container_ls(const command_context &) {
  r::table_options grid;
  grid.header = true;
  grid.borders = true;
  grid.header_style = style{.tm = text_modifier::bold};
  grid.accent = style{.fg = color::green};
  r::draw(r::table({{"NAME", "STATUS"},
                    {"container-1", "running"},
                    {"container-2", "running"}},
                   grid),
          std::cout, {});
  return 0;
}

} // namespace cherry_cli

static_assert(cherry_cli::app::command_count() == 5);
static_assert(cherry_cli::app::find("init")->handler == &cherry_cli::cmd_init);
static_assert(cherry_cli::app::find("hello") == cherry_cli::app::find("greet"));
static_assert(cherry_cli::app::find("c") == cherry_cli::app::find("container"));
static_assert(cherry_cli::app::find("nope") == nullptr);
static_assert(cherry_cli::app::version() == "1.0.0");

int main(int argc, char **argv) {
  return cherry_cli::run(argc, argv);
}
