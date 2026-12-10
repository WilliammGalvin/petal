#include <cstdlib>
#include <iostream>
#include <map>
#include <optional>
#include <petal/output/help.hpp>
#include <petal/output/print.hpp>
#include <petal/petal.hpp>
#include <petal/render.hpp>
#include <string>
#include <string_view>

namespace {

using namespace petal;
namespace r = petal::render;

int failures = 0;

#define CHECK(...)                                                             \
  do {                                                                         \
    if (!(__VA_ARGS__)) {                                                      \
      std::cerr << "FAIL " << __FILE__ << ':' << __LINE__ << ": "              \
                << #__VA_ARGS__ << '\n';                                       \
      ++failures;                                                              \
    }                                                                          \
  } while (false)

using env_map = std::map<std::string, std::string, std::less<>>;

env_lookup lookup_for(const env_map &env) {
  return [&env](std::string_view name) -> std::optional<std::string_view> {
    const auto it = env.find(name);
    if (it == env.end())
      return std::nullopt;
    return std::string_view{it->second};
  };
}

color_detection
detect(const env_map &env, bool tty,
       platform::kind kind = platform::kind::posix,
       std::optional<color_profile> explicit_profile = std::nullopt) {
  return detect_color(lookup_for(env), tty, kind, explicit_profile);
}

void test_detection_precedence() {
  const color_detection dumb{color_profile::none, false};
  const color_detection none_keep{color_profile::none, true};

  // Explicit override wins over everything.
  CHECK(detect({{"NO_COLOR", "1"}, {"TERM", "dumb"}}, false,
               platform::kind::posix, color_profile::truecolor) ==
        color_detection{color_profile::truecolor, true});
  CHECK(detect({{"TERM", "xterm"}}, true, platform::kind::posix,
               color_profile::none) == none_keep);

  // NO_COLOR non-empty: no color, decorations kept; it beats FORCE_COLOR.
  CHECK(detect({{"NO_COLOR", "1"}, {"TERM", "xterm"}}, true) == none_keep);
  CHECK(detect({{"NO_COLOR", ""}, {"TERM", "xterm"}}, true) ==
        color_detection{color_profile::ansi16, true});
  CHECK(detect({{"NO_COLOR", "1"}, {"FORCE_COLOR", "3"}}, true) == none_keep);

  // FORCE_COLOR levels; a forced level bypasses dumb/non-TTY.
  CHECK(detect({{"FORCE_COLOR", "0"}, {"TERM", "xterm"}}, true) == none_keep);
  CHECK(detect({{"FORCE_COLOR", "1"}}, false) ==
        color_detection{color_profile::ansi16, true});
  CHECK(detect({{"FORCE_COLOR", "2"}, {"COLORTERM", "truecolor"}}, true) ==
        color_detection{color_profile::ansi256, true});
  CHECK(detect({{"FORCE_COLOR", "3"}, {"TERM", "dumb"}}, false) ==
        color_detection{color_profile::truecolor, true});

  // CLICOLOR_FORCE forces at least ansi16, upgrading to the hint.
  CHECK(detect({{"CLICOLOR_FORCE", "1"}, {"TERM", "dumb"}}, false) ==
        color_detection{color_profile::ansi16, true});
  CHECK(detect({{"CLICOLOR_FORCE", "1"},
                {"COLORTERM", "truecolor"},
                {"TERM", "dumb"}},
               false) == color_detection{color_profile::truecolor, true});
  CHECK(detect({{"CLICOLOR_FORCE", "0"}, {"TERM", "xterm"}}, true) ==
        color_detection{color_profile::ansi16, true});

  // CLICOLOR=0 disables color but keeps decorations, unless forced.
  CHECK(detect({{"CLICOLOR", "0"}, {"TERM", "xterm"}}, true) == none_keep);
  CHECK(detect({{"CLICOLOR", "0"}, {"FORCE_COLOR", "2"}}, false) ==
        color_detection{color_profile::ansi256, true});

  // TERM=dumb/unknown: no styling at all unless forced (above).
  CHECK(detect({{"TERM", "dumb"}}, true) == dumb);
  CHECK(detect({{"TERM", "unknown"}}, true) == dumb);
  CHECK(detect({{"TERM", "dumb"}, {"COLORTERM", "truecolor"}}, true) == dumb);

  // Non-TTY without a force: nothing is emitted.
  CHECK(detect({{"TERM", "xterm-256color"}}, false) == dumb);

  // Hints on a TTY.
  CHECK(detect({{"TERM", "xterm"}}, true) ==
        color_detection{color_profile::ansi16, true});
  CHECK(detect({{"TERM", "xterm-256color"}}, true) ==
        color_detection{color_profile::ansi256, true});
  CHECK(detect({{"TERM", "xterm"}, {"COLORTERM", "truecolor"}}, true) ==
        color_detection{color_profile::truecolor, true});
  CHECK(detect({{"TERM", "xterm-256color"}, {"COLORTERM", "24bit"}}, true) ==
        color_detection{color_profile::truecolor, true});

  // TERM absent/empty: POSIX none (decorations kept), Windows ansi16
  // on a TTY and none off it.
  CHECK(detect({}, true) == none_keep);
  CHECK(detect({{"TERM", ""}}, true) == none_keep);
  CHECK(detect({{"COLORTERM", "truecolor"}}, true) ==
        color_detection{color_profile::truecolor, true});
  CHECK(detect({}, true, platform::kind::windows) ==
        color_detection{color_profile::ansi16, true});
  CHECK(detect({}, false, platform::kind::windows) == dumb);
}

std::string render_styled(const style &st, color_profile profile) {
  return r::render_to_string(r::text("hi", st),
                             {.width = 20, .profile = profile});
}

void test_profile_snapshots() {
  const style red{.fg = color::red};
  CHECK(render_styled(red, color_profile::ansi16) == "\033[31mhi\033[0m\n");
  CHECK(render_styled(red, color_profile::ansi256) == "\033[31mhi\033[0m\n");
  CHECK(render_styled(red, color_profile::truecolor) == "\033[31mhi\033[0m\n");
  CHECK(render_styled(red, color_profile::none) == "hi\n");

  const style indexed{.fg = color::indexed(196)};
  CHECK(render_styled(indexed, color_profile::truecolor) ==
        "\033[38;5;196mhi\033[0m\n");
  CHECK(render_styled(indexed, color_profile::ansi256) ==
        "\033[38;5;196mhi\033[0m\n");
  // 196 is pure red (255,0,0): nearest ansi16 is bright red.
  CHECK(render_styled(indexed, color_profile::ansi16) == "\033[91mhi\033[0m\n");
  CHECK(render_styled(indexed, color_profile::none) == "hi\n");

  const style rgb{.fg = color::rgb(255, 128, 0)};
  CHECK(render_styled(rgb, color_profile::truecolor) ==
        "\033[38;2;255;128;0mhi\033[0m\n");
  // Nearest ansi256 is 208 (255,135,0); nearest ansi16 is yellow
  // (205,205,0), closer than either red or bright yellow.
  CHECK(render_styled(rgb, color_profile::ansi256) ==
        "\033[38;5;208mhi\033[0m\n");
  CHECK(render_styled(rgb, color_profile::ansi16) == "\033[33mhi\033[0m\n");

  const style bg_rgb{.bg = color::rgb(1, 2, 3)};
  CHECK(render_styled(bg_rgb, color_profile::truecolor) ==
        "\033[48;2;1;2;3mhi\033[0m\n");

  // Profile none suppresses colors but keeps decorations.
  const style bold_red{.fg = color::red, .tm = text_modifier::bold};
  CHECK(render_styled(bold_red, color_profile::none) == "\033[1mhi\033[0m\n");
  CHECK(render_styled(bold_red, color_profile::ansi16) ==
        "\033[31m\033[1mhi\033[0m\n");

  // Decorations off (TERM=dumb semantics) keeps colors only.
  const r::context dumb_ctx{20, r::themes::plain, color_profile::ansi16, false};
  std::ostringstream out;
  r::text("hi", bold_red).render(dumb_ctx, out);
  CHECK(out.str() == "\033[31mhi\033[0m\n");

  // Both off: completely plain.
  const r::context plain_ctx{20, r::themes::plain, color_profile::none, false};
  std::ostringstream plain_out;
  r::text("hi", bold_red).render(plain_ctx, plain_out);
  CHECK(plain_out.str() == "hi\n");
}

std::string strip_ansi(std::string_view text) {
  std::string out;
  for (std::size_t i = 0; i < text.size();) {
    if (text[i] == '\033' && i + 1 < text.size() && text[i + 1] == '[') {
      i += 2;
      while (i < text.size() && !(text[i] >= '@' && text[i] <= '~'))
        ++i;
      if (i < text.size())
        ++i;
      continue;
    }
    out += text[i];
    ++i;
  }
  return out;
}

constexpr std::array<option, 1> help_options{{
    {.long_name = "alpha",
     .short_name = 'a',
     .description = "Alpha option",
     .flags = option_flag::none},
}};

inline constexpr r::theme help_theme{
    .border = style{.fg = color::blue},
    .heading = style{.fg = color::cyan, .tm = text_modifier::bold},
    .option = style{.fg = color::yellow},
    .description = style{.fg = color::green},
    .muted = style{.fg = color::bright_black},
};

int dummy_handler(const command_context &) {
  return 0;
}

struct themed_cli {
  static constexpr std::string_view name = "demo";
  static constexpr help_style help{.layout = help_layout::vertical,
                                   .palette = &help_theme,
                                   .profile = color_profile::ansi16};
  static constexpr std::array<command, 1> commands{{
      {.name = "build",
       .description = "Build things",
       .handler = &dummy_handler},
  }};
};

void test_themed_help() {
  static constexpr command cmd{
      .name = "build",
      .description = "Build things",
      .options = help_options,
      .handler = nullptr,
  };

  help_style plain_style{};
  plain_style.layout = help_layout::vertical;
  std::ostringstream plain_out;
  render_command_help(plain_out, "demo", cmd, plain_style, 80);
  const std::string plain = plain_out.str();
  CHECK(plain.find('\033') == std::string::npos);
  CHECK(plain.find("Usage: demo build [options]") != std::string::npos);

  help_style themed_style{};
  themed_style.layout = help_layout::vertical;
  themed_style.palette = &help_theme;
  themed_style.profile = color_profile::ansi16;
  std::ostringstream themed_out;
  render_command_help(themed_out, "demo", cmd, themed_style, 80);
  const std::string themed = themed_out.str();

  // Heading, option, and description roles are visibly applied...
  CHECK(themed.find("\033[36m\033[1mUsage:\033[0m") != std::string::npos);
  CHECK(themed.find("\033[33m-a, --alpha\033[0m") != std::string::npos);
  CHECK(themed.find("\033[32mAlpha option\033[0m") != std::string::npos);
  // ...and stripping the codes reproduces the byte-identical default.
  CHECK(strip_ansi(themed) == plain);

  // Profile none themed help: decorations remain, colors do not.
  help_style none_style = themed_style;
  none_style.profile = color_profile::none;
  std::ostringstream none_out;
  render_command_help(none_out, "demo", cmd, none_style, 80);
  const std::string none_themed = none_out.str();
  CHECK(none_themed.find("\033[1mUsage:\033[0m") != std::string::npos);
  CHECK(none_themed.find("\033[36m") == std::string::npos);
  CHECK(none_themed.find("\033[33m") == std::string::npos);
  CHECK(strip_ansi(none_themed) == plain);

  // The plain palette, even forced to a profile, changes nothing.
  help_style plain_palette_style{};
  plain_palette_style.layout = help_layout::vertical;
  plain_palette_style.palette = &r::themes::plain;
  plain_palette_style.profile = color_profile::truecolor;
  std::ostringstream plain_palette_out;
  render_command_help(plain_palette_out, "demo", cmd, plain_palette_style, 80);
  CHECK(plain_palette_out.str() == plain);

  // A themed Config gets colored help through cli<> as well.
  std::ostringstream cli_out;
  cli<themed_cli>::print_help(cli_out);
  CHECK(cli_out.str().find("\033[36m\033[1mUsage:\033[0m") !=
        std::string::npos);
  CHECK(cli_out.str().find("\033[33mbuild\033[0m") != std::string::npos);
}

} // namespace

int main() {
  test_detection_precedence();
  test_profile_snapshots();
  test_themed_help();

  if (failures != 0) {
    std::cerr << failures << " check(s) failed\n";
    return EXIT_FAILURE;
  }

  std::cout << "color tests passed\n";
  return EXIT_SUCCESS;
}
