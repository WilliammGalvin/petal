// SPDX-License-Identifier: MIT
#pragma once

// Color profiles, the `color` value type, profile-aware emission with
// truecolor -> ansi256 -> ansi16 downgrading, and environment-based
// profile detection.
//
// Detection precedence (platform-aware, see the design spec 6.3):
//   explicit override
//   > NO_COLOR non-empty        => profile none, decorations kept
//   > FORCE_COLOR 0/1/2/3, CLICOLOR_FORCE (!=0), CLICOLOR=0
//   > TERM=dumb/unknown         => profile none, decorations off
//   > non-TTY                   => profile none, decorations off
//   > COLORTERM/TERM hints      => truecolor / ansi256 / ansi16
// TERM absent/empty: POSIX => none unless forced; Windows => ansi16 when
// TTY. A forced profile is the FORCE_COLOR level when given, otherwise
// the COLORTERM/TERM hint, at minimum ansi16.
//
// The pure detection function takes an injectable environment lookup (and
// TTY/platform inputs), so tests need no setenv. The stream helper reads
// the real environment and the platform seam; its result is computed per
// call and carried by render contexts for the duration of a draw, never
// cached in process-global state.

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <optional>
#include <ostream>
#include <petal/output/ansi.hpp>
#include <petal/platform/terminal.hpp>
#include <sstream>
#include <string>
#include <string_view>

namespace petal {

enum class color_profile : std::uint8_t { none, ansi16, ansi256, truecolor };

struct color {
  enum class kind : std::uint8_t {
    default_fg,
    default_bg,
    ansi16,
    indexed256,
    rgb,
  };

  kind type{kind::default_fg};
  // Index for ansi16 (0-15) and indexed256 (0-255) colors.
  std::uint8_t index{};
  // Components for rgb colors.
  std::array<std::uint8_t, 3> components{};

  static const color default_fg;
  static const color default_bg;
  static const color black;
  static const color red;
  static const color green;
  static const color yellow;
  static const color blue;
  static const color magenta;
  static const color cyan;
  static const color white;
  static const color bright_black;
  static const color bright_red;
  static const color bright_green;
  static const color bright_yellow;
  static const color bright_blue;
  static const color bright_magenta;
  static const color bright_cyan;
  static const color bright_white;

  static constexpr color ansi16(std::uint8_t value) noexcept {
    return color{kind::ansi16, static_cast<std::uint8_t>(value & 0x0FU), {}};
  }

  static constexpr color indexed(std::uint8_t value) noexcept {
    return color{kind::indexed256, value, {}};
  }

  static constexpr color indexed256(std::uint8_t value) noexcept {
    return indexed(value);
  }

  static constexpr color rgb(std::uint8_t r, std::uint8_t g,
                             std::uint8_t b) noexcept {
    return color{kind::rgb, 0, {r, g, b}};
  }

  constexpr bool is_default() const noexcept {
    return type == kind::default_fg || type == kind::default_bg;
  }

  friend constexpr bool operator==(color, color) = default;
};

inline constexpr color color::default_fg{color::kind::default_fg, 0, {}};
inline constexpr color color::default_bg{color::kind::default_bg, 0, {}};
inline constexpr color color::black{color::kind::ansi16, 0, {}};
inline constexpr color color::red{color::kind::ansi16, 1, {}};
inline constexpr color color::green{color::kind::ansi16, 2, {}};
inline constexpr color color::yellow{color::kind::ansi16, 3, {}};
inline constexpr color color::blue{color::kind::ansi16, 4, {}};
inline constexpr color color::magenta{color::kind::ansi16, 5, {}};
inline constexpr color color::cyan{color::kind::ansi16, 6, {}};
inline constexpr color color::white{color::kind::ansi16, 7, {}};
inline constexpr color color::bright_black{color::kind::ansi16, 8, {}};
inline constexpr color color::bright_red{color::kind::ansi16, 9, {}};
inline constexpr color color::bright_green{color::kind::ansi16, 10, {}};
inline constexpr color color::bright_yellow{color::kind::ansi16, 11, {}};
inline constexpr color color::bright_blue{color::kind::ansi16, 12, {}};
inline constexpr color color::bright_magenta{color::kind::ansi16, 13, {}};
inline constexpr color color::bright_cyan{color::kind::ansi16, 14, {}};
inline constexpr color color::bright_white{color::kind::ansi16, 15, {}};

using env_lookup =
    std::function<std::optional<std::string_view>(std::string_view)>;

namespace detail {

// Standard xterm-style RGB values for the 16 base colors, used only to
// pick the nearest ansi16/ansi256 color when downgrading.
inline constexpr std::array<std::array<std::uint8_t, 3>, 16> ansi16_palette{{
    {{0, 0, 0}},
    {{205, 0, 0}},
    {{0, 205, 0}},
    {{205, 205, 0}},
    {{0, 0, 238}},
    {{205, 0, 205}},
    {{0, 205, 205}},
    {{229, 229, 229}},
    {{127, 127, 127}},
    {{255, 0, 0}},
    {{0, 255, 0}},
    {{255, 255, 0}},
    {{0, 0, 255}},
    {{255, 0, 255}},
    {{0, 255, 255}},
    {{255, 255, 255}},
}};

inline constexpr std::array<std::string_view, 16> ansi16_fg_codes{{
    ansi::colors::black,
    ansi::colors::red,
    ansi::colors::green,
    ansi::colors::yellow,
    ansi::colors::blue,
    ansi::colors::magenta,
    ansi::colors::cyan,
    ansi::colors::white,
    ansi::colors::bright_black,
    ansi::colors::bright_red,
    ansi::colors::bright_green,
    ansi::colors::bright_yellow,
    ansi::colors::bright_blue,
    ansi::colors::bright_magenta,
    ansi::colors::bright_cyan,
    ansi::colors::bright_white,
}};

inline constexpr std::array<std::string_view, 16> ansi16_bg_codes{{
    ansi::colors::bg_black,
    ansi::colors::bg_red,
    ansi::colors::bg_green,
    ansi::colors::bg_yellow,
    ansi::colors::bg_blue,
    ansi::colors::bg_magenta,
    ansi::colors::bg_cyan,
    ansi::colors::bg_white,
    ansi::colors::bg_bright_black,
    ansi::colors::bg_bright_red,
    ansi::colors::bg_bright_green,
    ansi::colors::bg_bright_yellow,
    ansi::colors::bg_bright_blue,
    ansi::colors::bg_bright_magenta,
    ansi::colors::bg_bright_cyan,
    ansi::colors::bg_bright_white,
}};

constexpr std::array<std::uint8_t, 3>
indexed256_to_rgb(std::uint8_t value) noexcept {
  if (value < 16)
    return ansi16_palette[value];

  if (value < 232) {
    constexpr std::array<std::uint8_t, 6> levels{0, 95, 135, 175, 215, 255};
    const std::uint8_t rest = static_cast<std::uint8_t>(value - 16);
    return {levels[static_cast<std::size_t>(rest / 36)],
            levels[static_cast<std::size_t>((rest / 6) % 6)],
            levels[static_cast<std::size_t>(rest % 6)]};
  }

  const std::uint8_t gray =
      static_cast<std::uint8_t>(8U + 10U * static_cast<unsigned>(value - 232));
  return {gray, gray, gray};
}

constexpr int rgb_distance_squared(std::array<std::uint8_t, 3> lhs,
                                   std::array<std::uint8_t, 3> rhs) noexcept {
  int total = 0;
  for (std::size_t i = 0; i < 3; ++i) {
    const int diff = static_cast<int>(lhs[i]) - static_cast<int>(rhs[i]);
    total += diff * diff;
  }
  return total;
}

constexpr std::uint8_t nearest_ansi16(std::uint8_t r, std::uint8_t g,
                                      std::uint8_t b) noexcept {
  const std::array<std::uint8_t, 3> target{r, g, b};
  std::uint8_t best = 0;
  int best_distance = rgb_distance_squared(target, ansi16_palette[0]);
  for (std::uint8_t i = 1; i < 16; ++i) {
    const int distance = rgb_distance_squared(target, ansi16_palette[i]);
    if (distance < best_distance) {
      best_distance = distance;
      best = i;
    }
  }
  return best;
}

constexpr std::uint8_t nearest_ansi256(std::uint8_t r, std::uint8_t g,
                                       std::uint8_t b) noexcept {
  const std::array<std::uint8_t, 3> target{r, g, b};
  std::uint8_t best = 0;
  int best_distance = rgb_distance_squared(target, indexed256_to_rgb(0));
  for (int i = 1; i < 256; ++i) {
    const auto candidate = static_cast<std::uint8_t>(i);
    const int distance =
        rgb_distance_squared(target, indexed256_to_rgb(candidate));
    if (distance < best_distance) {
      best_distance = distance;
      best = candidate;
    }
  }
  return best;
}

inline void write_ansi16_code(std::ostream &out, std::uint8_t index,
                              bool background) {
  const auto slot = static_cast<std::size_t>(index & 0x0FU);
  out << (background ? ansi16_bg_codes[slot] : ansi16_fg_codes[slot]);
}

// Writes the closest sequence for `c` the profile can express: ansi16
// colors keep their classic codes at every profile above none, indexed
// colors use fg256/bg256, and rgb colors use fg_rgb/bg_rgb at truecolor,
// falling back to the nearest ansi256 and then ansi16 entry.
inline void write_color_code(std::ostream &out, color c, bool background,
                             color_profile profile) {
  if (profile == color_profile::none || c.is_default())
    return;

  switch (c.type) {
  case color::kind::ansi16:
    write_ansi16_code(out, c.index, background);
    return;
  case color::kind::indexed256:
    if (profile == color_profile::ansi16) {
      const auto rgb = indexed256_to_rgb(c.index);
      write_ansi16_code(out, nearest_ansi16(rgb[0], rgb[1], rgb[2]),
                        background);
    } else {
      out << (background ? ansi::bg256(c.index) : ansi::fg256(c.index));
    }
    return;
  case color::kind::rgb: {
    const std::uint8_t r = c.components[0];
    const std::uint8_t g = c.components[1];
    const std::uint8_t b = c.components[2];
    if (profile == color_profile::truecolor) {
      out << (background ? ansi::bg_rgb(r, g, b) : ansi::fg_rgb(r, g, b));
    } else if (profile == color_profile::ansi256) {
      const std::uint8_t index = nearest_ansi256(r, g, b);
      if (index < 16)
        write_ansi16_code(out, index, background);
      else
        out << (background ? ansi::bg256(index) : ansi::fg256(index));
    } else {
      write_ansi16_code(out, nearest_ansi16(r, g, b), background);
    }
    return;
  }
  case color::kind::default_fg:
  case color::kind::default_bg:
    return;
  }
}

inline std::string color_code(color c, bool background, color_profile profile) {
  std::ostringstream out;
  write_color_code(out, c, background, profile);
  return out.str();
}

inline std::optional<std::string_view> getenv_lookup(std::string_view name) {
  // The platform seam returns an owning copy (std::getenv is deprecated
  // on MSVC). The thread_local buffer keeps the returned view valid
  // until the next lookup, which matches how detection consumes values
  // (each value is used before the next env_value call).
  thread_local std::string buffer;
  std::optional<std::string> value = platform::environment_variable(name);
  if (!value.has_value())
    return std::nullopt;
  buffer = std::move(*value);
  return std::string_view{buffer};
}

inline std::optional<std::string_view> env_value(const env_lookup &lookup,
                                                 std::string_view name) {
  if (!lookup)
    return std::nullopt;
  return lookup(name);
}

inline bool env_nonempty(const env_lookup &lookup, std::string_view name) {
  const std::optional<std::string_view> value = env_value(lookup, name);
  return value.has_value() && !value->empty();
}

constexpr int profile_rank(color_profile profile) noexcept {
  switch (profile) {
  case color_profile::none:
    return 0;
  case color_profile::ansi16:
    return 1;
  case color_profile::ansi256:
    return 2;
  case color_profile::truecolor:
    return 3;
  }
  return 0;
}

constexpr color_profile max_profile(color_profile lhs,
                                    color_profile rhs) noexcept {
  return profile_rank(lhs) >= profile_rank(rhs) ? lhs : rhs;
}

// Profile hinted by COLORTERM/TERM alone, ignoring force/dumb/TTY rules
// handled by detect_color(). Absent TERM resolves by platform family.
inline color_profile profile_hint(const env_lookup &lookup,
                                  platform::kind kind) {
  const std::optional<std::string_view> colorterm =
      env_value(lookup, "COLORTERM");
  if (colorterm.has_value() &&
      (*colorterm == "truecolor" || *colorterm == "24bit"))
    return color_profile::truecolor;

  const std::optional<std::string_view> term = env_value(lookup, "TERM");
  if (term.has_value() && !term->empty()) {
    if (*term == "dumb" || *term == "unknown")
      return color_profile::none;
    if (term->find("256color") != std::string_view::npos)
      return color_profile::ansi256;
    return color_profile::ansi16;
  }

  return kind == platform::kind::windows ? color_profile::ansi16
                                         : color_profile::none;
}

// Parses FORCE_COLOR. Sets `force_off` for level 0 and returns the
// forced level for 1/2/3 (clamped); any other non-empty value forces
// ansi16. An absent or empty variable does not force.
inline std::optional<color_profile> force_color_level(const env_lookup &lookup,
                                                      bool &force_off) {
  force_off = false;
  const std::optional<std::string_view> value =
      env_value(lookup, "FORCE_COLOR");
  if (!value.has_value() || value->empty())
    return std::nullopt;

  const std::string_view text = *value;
  if (text == "0" || text == "false") {
    force_off = true;
    return std::nullopt;
  }
  if (text == "1" || text == "true")
    return color_profile::ansi16;
  if (text == "2")
    return color_profile::ansi256;
  if (text == "3")
    return color_profile::truecolor;

  bool digits = true;
  unsigned level = 0;
  for (const char ch : text) {
    if (ch < '0' || ch > '9') {
      digits = false;
      break;
    }
    level = level * 10U + static_cast<unsigned>(ch - '0');
    if (level > 3U)
      level = 3U;
  }
  if (digits) {
    if (level == 0U) {
      force_off = true;
      return std::nullopt;
    }
    if (level == 1U)
      return color_profile::ansi16;
    if (level == 2U)
      return color_profile::ansi256;
    return color_profile::truecolor;
  }
  return color_profile::ansi16;
}

} // namespace detail

struct color_detection {
  color_profile profile{color_profile::none};
  // Decorations (bold/underline/etc.) survive profile none except where
  // detection turns them off outright (TERM=dumb/unknown, non-TTY
  // without a force). This distinguishes NO_COLOR (decorations kept)
  // from TERM=dumb (no styling at all).
  bool decorations{true};

  friend constexpr bool operator==(color_detection, color_detection) = default;

  constexpr bool color_enabled() const noexcept {
    return profile != color_profile::none;
  }
};

[[nodiscard]] inline color_detection
detect_color(const env_lookup &lookup, bool is_tty, platform::kind kind,
             std::optional<color_profile> explicit_profile = std::nullopt) {
  if (explicit_profile.has_value())
    return color_detection{*explicit_profile, true};

  if (detail::env_nonempty(lookup, "NO_COLOR"))
    return color_detection{color_profile::none, true};

  bool force_off = false;
  const std::optional<color_profile> forced =
      detail::force_color_level(lookup, force_off);
  if (force_off)
    return color_detection{color_profile::none, true};
  if (forced.has_value())
    return color_detection{*forced, true};

  const std::optional<std::string_view> clicolor_force =
      detail::env_value(lookup, "CLICOLOR_FORCE");
  if (clicolor_force.has_value() && !clicolor_force->empty() &&
      *clicolor_force != "0") {
    const color_profile hint = detail::profile_hint(lookup, kind);
    return color_detection{detail::max_profile(hint, color_profile::ansi16),
                           true};
  }

  const std::optional<std::string_view> clicolor =
      detail::env_value(lookup, "CLICOLOR");
  if (clicolor.has_value() && *clicolor == "0")
    return color_detection{color_profile::none, true};

  const std::optional<std::string_view> term =
      detail::env_value(lookup, "TERM");
  if (term.has_value() && (*term == "dumb" || *term == "unknown"))
    return color_detection{color_profile::none, false};

  if (!is_tty)
    return color_detection{color_profile::none, false};

  const color_profile hint = detail::profile_hint(lookup, kind);
  if (hint != color_profile::none)
    return color_detection{hint, true};

  // TERM absent/empty on POSIX with no COLORTERM hint: no color profile,
  // but decorations are not ruled out by an absent variable alone.
  return color_detection{color_profile::none, true};
}

[[nodiscard]] inline color_detection
detect_color(bool is_tty, platform::kind kind,
             std::optional<color_profile> explicit_profile = std::nullopt) {
  return detect_color(env_lookup{&detail::getenv_lookup}, is_tty, kind,
                      explicit_profile);
}

[[nodiscard]] inline color_detection
detect_color_for_stream(const std::ostream &stream) {
  const bool tty = platform::is_terminal(stream);
  if (tty)
    platform::enable_virtual_terminal(stream);
  return detect_color(env_lookup{&detail::getenv_lookup}, tty,
                      platform::host_kind());
}

// --- Compile-time checks: color is a literal, constexpr value. ---
static_assert(color::default_fg.is_default());
static_assert(color::default_bg.is_default());
static_assert(color{}.is_default());
static_assert(color::red == color::ansi16(1));
static_assert(color::bright_red == color::ansi16(9));
static_assert(color::bright_white == color::ansi16(15));
static_assert(color::indexed(196).index == 196);
static_assert(color::rgb(1, 2, 3).components[2] == 3);
static_assert(detail::indexed256_to_rgb(196) ==
              std::array<std::uint8_t, 3>{255, 0, 0});
static_assert(detail::nearest_ansi16(255, 0, 0) == 9);

} // namespace petal
