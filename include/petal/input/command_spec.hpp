// SPDX-License-Identifier: MIT
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace petal {

enum class option_flag : std::uint8_t {
  none = 0,
  takes_value = 1u << 0,
  repeatable = 1u << 1,
  counted = 1u << 2,
  negatable = 1u << 3,
  required = 1u << 4,
  hidden = 1u << 5,
};

constexpr option_flag operator|(option_flag lhs, option_flag rhs) noexcept {
  return static_cast<option_flag>(static_cast<std::uint8_t>(lhs) |
                                  static_cast<std::uint8_t>(rhs));
}

constexpr option_flag &operator|=(option_flag &lhs, option_flag rhs) noexcept {
  lhs = lhs | rhs;
  return lhs;
}

inline constexpr bool has_flag(option_flag value, option_flag flag) noexcept {
  return (static_cast<std::uint8_t>(value) &
          static_cast<std::uint8_t>(flag)) != 0;
}

struct option {
  std::string_view long_name;
  char short_name{};
  std::string_view description;
  std::string_view value_name{};
  std::string_view default_value{};
  option_flag flags{option_flag::none};
};

struct positional {
  std::string_view name;
  std::string_view description;
  bool required{false};
  bool variadic{false};
};

enum class help_layout : std::uint8_t { vertical, horizontal, auto_ };

struct help_style {
  help_layout layout{help_layout::auto_};
  std::size_t max_width{0};
  std::size_t indent{2};
  std::size_t column_gap{2};
  bool show_defaults{true};
};

struct option_state {
  bool seen{false};
  bool negated{false};
  int count{0};
  std::vector<std::string_view> values;
};

class command_context;

using handler_fn = int (*)(const command_context &);

struct command {
  std::string_view name;
  std::string_view description;
  std::span<const option> options{};
  std::span<const positional> positionals{};
  // Full usage suffix shown after "Usage: ". Leave empty to generate it.
  std::string_view usage{};
  std::string_view epilog{};
  handler_fn handler{nullptr};
};

} // namespace petal
