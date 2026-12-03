// SPDX-License-Identifier: MIT
#pragma once

// Compile-time customization: petal CLI configs are constexpr.
//
// A CLI config is a user-defined struct with:
//   static constexpr std::string_view name = "...";
//   static constexpr help_style help{...};          // optional
//   static constexpr std::array<command, N> commands{{...}};
// Everything user-facing is constexpr-configurable with static_assert
// diagnostics: command/option/positional names, uniqueness, reserved words
// ('help', 'version', '-h'), required=>takes_value, counted exclusivity,
// negatable restrictions, positional ordering (required-before-optional,
// variadic last), and handler presence. See command_spec.hpp for the spec
// types and the static-storage requirement for option/positional arrays.
//
// Runtime boundary: argv parsing stays runtime, as it must. The constexpr
// surface is the config table itself: command_count(), commands(), find(),
// and the sorted command table are constexpr; run()/dispatch()/print_help()/
// print_command_help() perform I/O and argument parsing at runtime.
//
// Static storage: command::options/positionals are spans into option/
// positional arrays. Declare those arrays `static constexpr` at
// namespace/class scope (or `static constexpr` inside a function) so the
// span is a constant expression. A plain local `constexpr` array has automatic
// storage duration and cannot back a constexpr span: compilation fails, and
// the view would dangle. At namespace scope `constexpr` already implies static
// storage, but spelling `static constexpr` documents the requirement.

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <iostream>
#include <iterator>
#include <ostream>
#include <petal/input/command_context.hpp>
#include <petal/input/command_parser.hpp>
#include <petal/input/command_spec.hpp>
#include <petal/output/help.hpp>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace petal {

using args_view = std::span<const std::string_view>;

inline constexpr int exit_ok = 0;
inline constexpr int exit_usage = 2;

struct empty_cli_config {
  static constexpr std::string_view name = "";
  static constexpr std::array<command, 0> commands{};
};

template <typename T>
concept cli_config = requires {
  { T::name } -> std::convertible_to<std::string_view>;
  { T::commands } -> std::ranges::input_range;
  requires std::same_as<std::ranges::range_value_t<decltype(T::commands)>,
                        command>;
};

namespace detail {

inline constexpr std::string_view reserved_help = "help";
inline constexpr std::string_view reserved_version = "version";

template <typename T>
concept has_help_style = requires {
  { T::help } -> std::convertible_to<help_style>;
};

template <cli_config C>
constexpr std::size_t command_count_v = std::size(C::commands);

consteval bool name_valid(std::string_view name) {
  if (name.empty() || name.front() == '-')
    return false;

  for (const char ch : name) {
    if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '=')
      return false;
  }

  return true;
}

consteval bool short_name_valid(char name) {
  if (name == '\0')
    return true;

  const auto ch = static_cast<unsigned char>(name);
  return ch >= 0x21U && ch <= 0x7EU && name != '-' && name != '=';
}

consteval bool options_valid(std::span<const option> options) {
  for (std::size_t i = 0; i < options.size(); ++i) {
    const option &opt = options[i];

    if (!name_valid(opt.long_name) || !short_name_valid(opt.short_name))
      return false;

    if (opt.long_name == reserved_help || opt.long_name == reserved_version)
      return false;

    if (opt.short_name == 'h')
      return false;

    const bool takes_value = has_flag(opt.flags, option_flag::takes_value);
    const bool counted = has_flag(opt.flags, option_flag::counted);
    const bool negatable = has_flag(opt.flags, option_flag::negatable);
    const bool repeatable = has_flag(opt.flags, option_flag::repeatable);
    const bool required = has_flag(opt.flags, option_flag::required);

    if (required && !takes_value)
      return false;

    if (counted && takes_value)
      return false;

    if (negatable && (takes_value || counted || repeatable))
      return false;

    for (std::size_t j = i + 1; j < options.size(); ++j) {
      if (opt.long_name == options[j].long_name)
        return false;

      if (opt.short_name != '\0' && opt.short_name == options[j].short_name)
        return false;
    }
  }

  return true;
}

consteval bool positionals_valid(std::span<const positional> positionals) {
  bool seen_optional = false;

  for (std::size_t i = 0; i < positionals.size(); ++i) {
    const positional &spec = positionals[i];

    if (!name_valid(spec.name))
      return false;

    if (spec.variadic && i + 1 != positionals.size())
      return false;

    if (!spec.required) {
      seen_optional = true;
    } else if (seen_optional) {
      return false;
    }

    for (std::size_t j = i + 1; j < positionals.size(); ++j) {
      if (spec.name == positionals[j].name)
        return false;
    }
  }

  return true;
}

template <cli_config C> consteval bool names_valid() {
  for (const command &cmd : C::commands) {
    if (!name_valid(cmd.name))
      return false;
  }

  return true;
}

template <cli_config C> consteval bool handlers_set() {
  for (const command &cmd : C::commands) {
    if (cmd.handler == nullptr)
      return false;
  }

  return true;
}

template <cli_config C> consteval bool names_unique() {
  const auto &cmds = C::commands;
  for (std::size_t i = 0; i < std::size(cmds); ++i) {
    for (std::size_t j = i + 1; j < std::size(cmds); ++j) {
      if (cmds[i].name == cmds[j].name)
        return false;
    }
  }

  return true;
}

template <cli_config C> consteval bool no_reserved_names() {
  for (const command &cmd : C::commands) {
    if (cmd.name == reserved_help || cmd.name == reserved_version)
      return false;
  }

  return true;
}

template <cli_config C> consteval bool options_valid_all() {
  for (const command &cmd : C::commands) {
    if (!options_valid(cmd.options))
      return false;
  }

  return true;
}

template <cli_config C> consteval bool positionals_valid_all() {
  for (const command &cmd : C::commands) {
    if (!positionals_valid(cmd.positionals))
      return false;
  }

  return true;
}

template <cli_config C> constexpr help_style help_style_of() {
  if constexpr (has_help_style<C>)
    return C::help;
  else
    return help_style{};
}

template <cli_config C> consteval auto make_command_table() {
  std::array<command, command_count_v<C>> table{};
  std::ranges::copy(C::commands, table.begin());
  std::ranges::sort(table, {}, &command::name);
  return table;
}

} // namespace detail

template <cli_config Config = empty_cli_config> class cli {
  static_assert(detail::names_valid<Config>(),
                "petal: command names must be non-empty, contain no "
                "whitespace, and must not start with '-'");
  static_assert(detail::handlers_set<Config>(),
                "petal: every command must have a handler function");
  static_assert(detail::names_unique<Config>(),
                "petal: command names must be unique");
  static_assert(detail::no_reserved_names<Config>(),
                "petal: command names must not be reserved words");
  static_assert(detail::options_valid_all<Config>(),
                "petal: option specs must have valid, unique names; 'help', "
                "'version', and '-h' are reserved; required implies a value; "
                "counted and value are exclusive; negatable flags cannot take "
                "values or repeat");
  static_assert(detail::positionals_valid_all<Config>(),
                "petal: positional specs must be named and unique, required "
                "must come before optional, and variadic must be last");

public:
  static constexpr int exit_ok = petal::exit_ok;
  static constexpr int exit_usage = petal::exit_usage;

  static constexpr std::size_t command_count() noexcept {
    return detail::command_count_v<Config>;
  }

  static constexpr const auto &commands() noexcept { return Config::commands; }

  // constexpr: sorted-table lookup over the compile-time config.
  static constexpr const command *find(std::string_view name) noexcept {
    const auto it = std::ranges::lower_bound(_table, name, {}, &command::name);
    return it != _table.end() && it->name == name ? &*it : nullptr;
  }

  // Runtime boundary: argv parsing and I/O stay runtime, as they must.
  [[nodiscard]] static int run(int argc, const char *const *argv,
                               std::ostream &out = std::cout,
                               std::ostream &err = std::cerr) {
    std::vector<std::string_view> args;
    if (argc > 1)
      args.assign(argv + 1, argv + argc);

    return dispatch(args, out, err);
  }

  [[nodiscard]] static int dispatch(args_view args, std::ostream &out = std::cout,
                                    std::ostream &err = std::cerr) {
    if (args.empty()) {
      print_help(err);
      return exit_usage;
    }

    const std::string_view first = args.front();
    if (first == detail::reserved_help || first == "-h" || first == "--help") {
      if (args.size() > 1) {
        if (const command *cmd = find(args[1])) {
          print_command_help(*cmd, out);
          return exit_ok;
        }
      }

      print_help(out);
      return exit_ok;
    }

    const command *cmd = find(first);
    if (!cmd) {
      err << _program_name() << ": unknown command '" << first << "'\n"
          << "Run '" << _program_name() << " help' for usage.\n";
      return exit_usage;
    }

    const args_view rest = args.subspan(1);
    if (_wants_help(rest)) {
      print_command_help(*cmd, out);
      return exit_ok;
    }

    parse_result parsed = parse_command(rest, *cmd);
    if (!parsed) {
      err << _program_name() << ": " << parsed.message << "\n"
          << "Run '" << _program_name() << " help " << cmd->name
          << "' for usage.\n";
      return exit_usage;
    }

    return cmd->handler(*parsed.context);
  }

  static void print_help(std::ostream &os) {
    render_help(os, _program_name(), _table, _style(), 0);
  }

  static void print_command_help(const command &cmd, std::ostream &os) {
    render_command_help(os, _program_name(), cmd, _style(), 0);
  }

private:
  static constexpr help_style _style() {
    return detail::help_style_of<Config>();
  }

  static bool _wants_help(args_view args) noexcept {
    for (const std::string_view arg : args) {
      if (arg == "--")
        return false;

      if (arg == "-h" || arg == "--help")
        return true;
    }

    return false;
  }

  static constexpr auto _table = detail::make_command_table<Config>();

  // Config-level constexpr smoke checks (also exercised in tests).
  static_assert(detail::help_style_of<empty_cli_config>().layout ==
                help_layout::auto_);
  // Negative examples (must NOT compile; kept as comments, not WILL_FAIL):
  //   struct bad_reserved { static constexpr std::string_view name = "app";
  //     static constexpr std::array<command, 1> commands{{
  //       {.name = "version", .handler = &some_handler}}}; };
  //   cli<bad_reserved>{};  -> rejected: command names must not be reserved.
  //   struct bad_dup { ... two commands named "go" ... };
  //   cli<bad_dup>{};       -> rejected: command names must be unique.

  static constexpr std::string_view _program_name() noexcept {
    return Config::name.empty() ? std::string_view{"app"} : Config::name;
  }
};

} // namespace petal
