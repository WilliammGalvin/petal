// SPDX-License-Identifier: MIT
#pragma once

// Compile-time customization surface for text styles.
//
// `style` is a literal, constexpr-constructible struct: pick fg/bg
// `color` values (bright colors are ansi16 indices 8-15) and text
// modifiers entirely at compile time with with_style()/with_text().
// Everything that touches the terminal is runtime: styling follows the
// color detection in <petal/output/color.hpp> for the destination
// stream, so profile none suppresses color sequences while decorations
// survive unless detection turned them off (TERM=dumb, non-TTY).

#include <iostream>
#include <ostream>
#include <petal/output/color.hpp>
#include <petal/output/text.hpp>
#include <string_view>

namespace petal {

struct style {
  color fg{color::default_fg};
  color bg{color::default_bg};
  text_modifier tm{text_modifier::none};

  constexpr bool plain() const noexcept {
    return fg == color::default_fg && bg == color::default_bg &&
           tm == text_modifier::none;
  }
};

template <typename T> struct styled {
  const T &value;
  style st;
};

namespace detail {

template <typename> inline constexpr bool is_styled_v = false;
template <typename T> inline constexpr bool is_styled_v<styled<T>> = true;

// Whether writing `st` under this profile/decorations policy would emit
// any escape sequence at all.
inline bool style_emits(const style &st, color_profile profile,
                        bool decorations) noexcept {
  if (st.plain())
    return false;
  if (profile != color_profile::none &&
      (!st.fg.is_default() || !st.bg.is_default()))
    return true;
  return decorations && st.tm != text_modifier::none;
}

template <typename T, typename F>
constexpr auto restyle(const T &v, F &&patch) {
  if constexpr (is_styled_v<T>) {
    T copy = v;
    patch(copy.st);
    return copy;
  } else {
    styled<T> s{v, {}};
    patch(s.st);
    return s;
  }
}

// Writes fg/bg color codes (downgraded to the profile) and text
// modifiers for `st`. Returns true when any sequence was emitted, so
// callers know whether a reset is needed after the chunk.
inline bool write_style(std::ostream &os, const style &st,
                        color_profile profile, bool decorations) {
  if (!style_emits(st, profile, decorations))
    return false;

  if (profile != color_profile::none) {
    if (!st.fg.is_default())
      write_color_code(os, st.fg, false, profile);
    if (!st.bg.is_default())
      write_color_code(os, st.bg, true, profile);
  }

  if (decorations && st.tm != text_modifier::none)
    os << to_string(st.tm);

  return true;
}

inline bool write_style(std::ostream &os, const style &st) {
  const color_detection detection = detect_color_for_stream(os);
  return write_style(os, st, detection.profile, detection.decorations);
}

} // namespace detail

template <typename T> constexpr auto with_text(const T &v, text_modifier tm) {
  return detail::restyle(v, [=](style &s) { s.tm = s.tm | tm; });
}

template <typename T> constexpr auto with_style(const T &v, style s) {
  return detail::restyle(v, [=](style &st) { st = s; });
}

template <typename T>
std::ostream &operator<<(std::ostream &os, const styled<T> &s) {
  if (s.st.plain())
    return os << s.value;

  const color_detection detection = detect_color_for_stream(os);
  const bool emitted =
      detail::write_style(os, s.st, detection.profile, detection.decorations);
  os << s.value;
  if (emitted)
    os << ansi::reset;
  return os;
}

inline void print(std::string_view message, style st = {}) {
  if (st.plain()) {
    std::cout << message;
    return;
  }

  const color_detection detection = detect_color_for_stream(std::cout);
  const bool emitted = detail::write_style(std::cout, st, detection.profile,
                                           detection.decorations);
  std::cout << message;
  if (emitted)
    std::cout << ansi::reset;
}

inline void println(std::string_view message, style st = {}) {
  print(message, st);
  std::cout << '\n';
}

// --- Compile-time checks: style is literal and constexpr-built. ---
static_assert(style{}.plain());
static_assert(!style{.fg = color::red}.plain());
namespace constexpr_checks {
inline constexpr style k_heading{.fg = color::cyan, .tm = text_modifier::bold};
static_assert(k_heading.fg == color::cyan);
static_assert(has_flag(k_heading.tm, text_modifier::bold));
static_assert(color::bright_red == color::ansi16(9));
static_assert(with_style("x", style{.fg = color::red}).st.fg == color::red);
static_assert(with_style("x", style{.fg = color::bright_red}).st.fg ==
              color::ansi16(9));
static_assert(with_text("x", text_modifier::bold).st.tm == text_modifier::bold);
} // namespace constexpr_checks

} // namespace petal
