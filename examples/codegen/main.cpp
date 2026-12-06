#include <array>
#include <cctype>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <petal/output/print.hpp>

#include "cherry.cli.hpp"

namespace {

std::optional<petal::color> parse_color(std::string_view name) {
  static constexpr std::array<std::pair<std::string_view, petal::color>, 8>
      colors{{
          {"black", petal::color::black}, {"red", petal::color::red},
          {"green", petal::color::green}, {"yellow", petal::color::yellow},
          {"blue", petal::color::blue},   {"magenta", petal::color::magenta},
          {"cyan", petal::color::cyan},   {"white", petal::color::white},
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

} // namespace

namespace cherry {

int cmd_greet(const petal::command_context &ctx) {
  using namespace petal;

  const std::optional<color> chosen = parse_color(ctx.value("color").value_or(""));
  if (!chosen) {
    std::cerr << "cherry: unknown colour\n";
    return exit_usage;
  }

  const bool shout = ctx.flag("shout");
  const bool styled = ctx.flag("style");

  for (std::string_view name : ctx.positionals()) {
    std::string text{name};
    if (shout)
      uppercase(text);

    if (styled)
      std::cout << "Hello, "
                << with_text(fg(text, *chosen, true), text_modifier::bold)
                << "!\n";
    else
      std::cout << "Hello, " << text << "!\n";
  }

  return 0;
}

int cmd_container_ls(const petal::command_context &) {
  std::cout << "container-1\ncontainer-2\n";
  return 0;
}

} // namespace cherry

int main(int argc, char **argv) { return cherry::run(argc, argv); }
