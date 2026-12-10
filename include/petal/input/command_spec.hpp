// SPDX-License-Identifier: MIT
#pragma once

// Compile-time customization surface for CLI specs.
//
// Everything in this header is a literal type: option, positional,
// help_style, and command are aggregate, constexpr-constructible structs.
// A CLI config is a user-defined struct with `name`, an optional
// `static constexpr std::string_view version`, an optional
// `static constexpr help_style help`, and a `commands` array; petal
// validates it with static_assert diagnostics (see <petal/petal.hpp>).
//
// Static-storage requirement: command::options, command::positionals,
// command::aliases, and command::subcommands are std::span views into
// arrays. Those arrays MUST have
// static storage duration (`static constexpr` at namespace/class scope, or
// `static constexpr` inside a function). A plain local `constexpr` array has
// automatic storage duration: the span pointing into it is not a constant
// expression and cannot initialize a constexpr command table, so compilation
// fails, and even if it compiled the view would dangle on return. At
// namespace scope `constexpr` already implies static storage duration, but
// spelling `static constexpr` explicitly documents the requirement and keeps
// the pattern correct when the table moves inside a function.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <petal/output/color.hpp>
#include <span>
#include <string_view>
#include <type_traits>
#include <vector>

namespace petal {

namespace render {
struct theme;
}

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
  return (static_cast<std::uint8_t>(value) & static_cast<std::uint8_t>(flag)) !=
         0;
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
  // Optional theme for colored help: heading/option/description/muted
  // roles style the corresponding help text. nullptr (the default)
  // keeps help byte-identical to the unthemed output.
  const render::theme *palette{nullptr};
  // Optional profile override for themed help; nullopt auto-detects
  // from the destination stream (see detect_color()).
  std::optional<color_profile> profile{};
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
  std::span<const std::string_view> aliases{};
  std::span<const option> options{};
  std::span<const positional> positionals{};
  std::span<const command> subcommands{};
  // Full usage suffix shown after "Usage: ". Leave empty to generate it.
  std::string_view usage{};
  std::string_view epilog{};
  handler_fn handler{nullptr};
};

// --- Compile-time checks: all spec types are literal and constexpr-built. ---
static_assert(std::is_trivially_copyable_v<option>);
static_assert(std::is_trivially_copyable_v<positional>);
static_assert(std::is_trivially_copyable_v<help_style>);
static_assert(std::is_trivially_copyable_v<command>);

namespace constexpr_checks {
inline constexpr option sample_option{
    .long_name = "jobs",
    .short_name = 'j',
    .description = "Parallel jobs",
    .value_name = "N",
    .default_value = "4",
    .flags = option_flag::takes_value,
};
static_assert(sample_option.long_name == "jobs");
static_assert(sample_option.short_name == 'j');
static_assert(has_flag(sample_option.flags, option_flag::takes_value));

inline constexpr positional sample_positional{
    .name = "input",
    .description = "Input file",
    .required = true,
};
static_assert(sample_positional.name == "input");
static_assert(sample_positional.required);
static_assert(!sample_positional.variadic);

inline constexpr help_style sample_help{.layout = help_layout::vertical,
                                        .max_width = 100,
                                        .indent = 2,
                                        .column_gap = 2,
                                        .show_defaults = true};
static_assert(sample_help.layout == help_layout::vertical);
static_assert(sample_help.max_width == 100);
static_assert(sample_help.show_defaults);

// Negative examples (must NOT compile; kept as comments, not WILL_FAIL):
//   constexpr option bad_required{.long_name = "level",
//                                 .flags = option_flag::required};
//     -> rejected: `required` implies `takes_value`.
//   constexpr option bad_counted{.long_name = "v",
//                                .flags = option_flag::counted |
//                                         option_flag::takes_value};
//     -> rejected: `counted` and value-taking are exclusive.
//   constexpr option bad_negatable{.long_name = "color",
//                                  .flags = option_flag::negatable |
//                                           option_flag::takes_value};
//     -> rejected: negatable flags cannot take values or repeat.
//   constexpr option bad_reserved{.long_name = "help"};
//     -> rejected: 'help', 'version', and '-h' are reserved.
} // namespace constexpr_checks

} // namespace petal
