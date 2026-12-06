#include <array>
#include <cctype>
#include <cstddef>
#include <iomanip>
#include <iostream>
#include <optional>
#include <petal/output/print.hpp>
#include <petal/petal.hpp>
#include <petal/ui/bool_input.hpp>
#include <petal/ui/line_input.hpp>
#include <petal/ui/multi_input.hpp>
#include <string>
#include <string_view>
#include <utility>

namespace {

using namespace petal;

std::optional<color> parse_color(std::string_view name) {
  static constexpr std::array<std::pair<std::string_view, color>, 8> colors{{
      {"black", color::black},     {"red", color::red},
      {"green", color::green},     {"yellow", color::yellow},
      {"blue", color::blue},       {"magenta", color::magenta},
      {"cyan", color::cyan},       {"white", color::white},
  }};

  for (const auto &[label, value] : colors) {
    if (name == label)
      return value;
  }

  return std::nullopt;
}

int cmd_echo(const command_context &ctx) {
  const bool number = ctx.flag("number");
  const bool upper = ctx.flag("upper");
  const auto args = ctx.positionals();

  std::cout << "Arguments (" << args.size() << "):\n";
  for (std::size_t i = 0; i < args.size(); ++i) {
    std::string text{args[i]};
    if (upper) {
      for (char &ch : text)
        ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    }

    std::cout << "  ";
    if (number)
      std::cout << '[' << i << "] ";

    std::cout << text << '\n';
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
    if (shout) {
      for (char &ch : text)
        ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    }

    std::cout << "Hello, ";
    if (styled)
      std::cout << with_text(fg(text, *parsed, true), text_modifier::bold);
    else
      std::cout << text;

    std::cout << "!\n";
  }

  return 0;
}

struct swatch {
  std::string_view name;
  color c;
};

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

  for (const auto &[name, c] : swatches)
    std::cout << std::left << std::setw(9) << name << fg("normal", c) << "  "
              << fg("bright", c, true) << "  " << bg("  bg  ", c) << ' '
              << bg("  bright bg  ", c, true) << '\n';

  std::cout << '\n'
            << with_text("bold", text_modifier::bold) << ' '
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

  println("Project setup", color::cyan, color_modifier::none,
          text_modifier::bold);

  multi_input level_prompt{"Log level?", levels, /*starting_idx=*/1};
  const std::size_t level = level_prompt.get_choice();
  const std::string name = get_text_input("Project name?", "my-app");
  const bool git = get_bool_input("Initialise a git repository?", true);

  std::cout << "\nname      : " << fg(name, color::green)
            << "\nlog level : " << fg(levels[level], color::green)
            << "\ngit       : "
            << fg(git ? "yes" : "no", git ? color::green : color::yellow)
            << '\n';
  return 0;
}

int cmd_container_ls(const command_context &) {
  std::cout << "container-1\ncontainer-2\n";
  return 0;
}

static constexpr std::array<std::string_view, 2> greet_aliases{{"hello", "hi"}};

static constexpr std::array<option, 3> greet_options{{
    {.long_name = "shout",
     .short_name = 's',
     .description = "Uppercase the greeting",
     .flags = option_flag::none},
    {.long_name = "color",
     .short_name = 'c',
     .description = "Greeting colour",
     .value_name = "COLOR",
     .default_value = "magenta",
     .flags = option_flag::takes_value},
    {.long_name = "style",
     .description = "Style the greeting",
     .default_value = "true",
     .flags = option_flag::negatable},
}};

static constexpr std::array<positional, 1> greet_positionals{{
    {.name = "name",
     .description = "Person to greet",
     .required = true,
     .variadic = true},
}};

static constexpr std::array<option, 2> echo_options{{
    {.long_name = "number",
     .short_name = 'n',
     .description = "Number the arguments",
     .flags = option_flag::none},
    {.long_name = "upper",
     .short_name = 'u',
     .description = "Uppercase the arguments",
     .flags = option_flag::none},
}};

static constexpr std::array<positional, 1> echo_positionals{{
    {.name = "arg",
     .description = "Text to print",
     .variadic = true},
}};

static constexpr std::array<std::string_view, 1> container_aliases{{"c"}};
static constexpr std::array<std::string_view, 1> container_ls_aliases{{"list"}};
static constexpr std::array<command, 1> container_subs{{
    {.name = "ls",
     .description = "List containers",
     .aliases = container_ls_aliases,
     .handler = &cmd_container_ls},
}};

struct demo_cli {
  static constexpr std::string_view name = "cherry";
  static constexpr std::string_view version = "1.0.0";
  static constexpr help_style help{.layout = help_layout::auto_};
  static constexpr std::array<command, 5> commands{{
      {.name = "init",
       .description = "Interactive project setup (prompts)",
       .handler = &cmd_init},

      {.name = "greet",
       .description = "Greet people (styled output)",
       .aliases = greet_aliases,
       .options = greet_options,
       .positionals = greet_positionals,
       .handler = &cmd_greet},

      {.name = "colors",
       .description = "Show the colour and text-style palette",
       .handler = &cmd_colors},

      {.name = "echo",
       .description = "Print the arguments a handler receives",
       .options = echo_options,
       .positionals = echo_positionals,
       .handler = &cmd_echo},

      {.name = "container",
       .description = "Manage containers",
       .aliases = container_aliases,
       .subcommands = container_subs,
       .handler = nullptr},
  }};
};

using app = cli<demo_cli>;

static_assert(app::command_count() == 5);
static_assert(app::find("init")->handler == &cmd_init);
static_assert(app::find("hello") == app::find("greet"));
static_assert(app::find("c") == app::find("container"));
static_assert(app::find("nope") == nullptr);
static_assert(app::version() == "1.0.0");

} // namespace

int main(int argc, char **argv) { return app::run(argc, argv); }
