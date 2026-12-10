// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>
#include <petal/output/ansi.hpp>
#include <string>
#include <string_view>

namespace petal {

enum class text_modifier : std::uint16_t {
  none = 0,
  bold = 1u << 0,
  dim = 1u << 1,
  italic = 1u << 2,
  underline = 1u << 3,
  blink = 1u << 4,
  reverse = 1u << 5,
  hidden = 1u << 6,
  strikethrough = 1u << 7,
  double_underline = 1u << 8,

  no_bold_dim = 1u << 9,
  no_italic = 1u << 10,
  no_underline = 1u << 11,
  no_blink = 1u << 12,
  no_reverse = 1u << 13,
  no_hidden = 1u << 14,
  no_strikethrough = 1u << 15,
};

constexpr text_modifier operator|(text_modifier lhs,
                                  text_modifier rhs) noexcept {
  return static_cast<text_modifier>(static_cast<std::uint16_t>(lhs) |
                                    static_cast<std::uint16_t>(rhs));
}

constexpr text_modifier &operator|=(text_modifier &lhs,
                                    text_modifier rhs) noexcept {
  lhs = lhs | rhs;
  return lhs;
}

inline constexpr bool has_flag(text_modifier value,
                               text_modifier flag) noexcept {
  return (static_cast<std::uint16_t>(value) &
          static_cast<std::uint16_t>(flag)) != 0;
}

inline std::string to_string(text_modifier m) {
  namespace mod = ansi::modifiers;

  std::string out;
  const auto add = [&](text_modifier flag, std::string_view code) {
    if (has_flag(m, flag))
      out += code;
  };

  add(text_modifier::bold, mod::bold);
  add(text_modifier::dim, mod::dim);
  add(text_modifier::italic, mod::italic);
  add(text_modifier::underline, mod::underline);
  add(text_modifier::blink, mod::blink);
  add(text_modifier::reverse, mod::reverse);
  add(text_modifier::hidden, mod::hidden);
  add(text_modifier::strikethrough, mod::strikethrough);
  add(text_modifier::double_underline, mod::double_underline);

  add(text_modifier::no_bold_dim, mod::no_bold_dim);
  add(text_modifier::no_italic, mod::no_italic);
  add(text_modifier::no_underline, mod::no_underline);
  add(text_modifier::no_blink, mod::no_blink);
  add(text_modifier::no_reverse, mod::no_reverse);
  add(text_modifier::no_hidden, mod::no_hidden);
  add(text_modifier::no_strikethrough, mod::no_strikethrough);

  return out;
}

} // namespace petal
