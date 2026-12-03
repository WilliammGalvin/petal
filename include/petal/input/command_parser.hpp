// SPDX-License-Identifier: MIT
#pragma once

#include <cstddef>
#include <optional>
#include <petal/input/command_context.hpp>
#include <petal/input/command_spec.hpp>
#include <span>
#include <string>
#include <string_view>

namespace petal {

enum class parse_error_code {
  none,
  unknown_option,
  missing_value,
  unexpected_value,
  duplicate_option,
  missing_required_option,
  missing_required_positional,
  too_many_positionals,
};

struct parse_result {
  std::optional<command_context> context;
  parse_error_code code{parse_error_code::none};
  std::string message;

  explicit operator bool() const noexcept { return context.has_value(); }
};

// Parses arguments that follow a command name against the command's specs.
parse_result parse_command(std::span<const std::string_view> args,
                           const command &spec);

} // namespace petal
