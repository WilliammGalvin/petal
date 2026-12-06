// SPDX-License-Identifier: MIT
#pragma once

// Compile-time customization: petal CLI configs are constexpr.
//
// A CLI config is a user-defined struct with:
//   static constexpr std::string_view name = "...";
//   static constexpr std::string_view version = "...";  // optional
//   static constexpr help_style help{...};              // optional
//   static constexpr std::array<command, N> commands{{...}};
// Everything user-facing is constexpr-configurable with static_assert
// diagnostics: command/option/positional names, uniqueness (including
// aliases), reserved words ('help', 'version', '-h', '-V'), required=>
// takes_value, counted exclusivity, negatable restrictions, positional
// ordering (required-before-optional, variadic last), handler presence
// (leaf commands must have a handler; intermediate commands with subcommands
// may omit it), and recursive subcommand validation. See command_spec.hpp
// for the spec types and the static-storage requirement for option/
// positional/alias/subcommand arrays.
//
// Runtime boundary: argv parsing stays runtime, as it must. The constexpr
// surface is the config table itself: command_count(), commands(), find(),
// and the sorted command table are constexpr; run()/dispatch()/print_help()/
// print_command_help()/print_version() perform I/O and argument parsing at
// runtime.
//
// Static storage: command::options/positionals/aliases/subcommands are spans
// into arrays. Declare those arrays `static constexpr` at namespace/class
// scope (or `static constexpr` inside a function) so the span is a constant
// expression. A plain local `constexpr` array has automatic storage duration
// and cannot back a constexpr span: compilation fails, and the view would
// dangle. At namespace scope `constexpr` already implies static storage, but
// spelling `static constexpr` documents the requirement.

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

template <typename T>
concept has_version = requires {
  { T::version } -> std::convertible_to<std::string_view>;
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

    if (opt.short_name == 'h' || opt.short_name == 'V')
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

consteval bool aliases_valid(std::span<const std::string_view> aliases) {
  for (std::size_t i = 0; i < aliases.size(); ++i) {
    if (!name_valid(aliases[i]))
      return false;
    if (aliases[i] == reserved_help || aliases[i] == reserved_version)
      return false;
    for (std::size_t j = i + 1; j < aliases.size(); ++j) {
      if (aliases[i] == aliases[j])
        return false;
    }
  }
  return true;
}

// True when `name` matches the command name or one of its aliases.
constexpr bool command_matches(const command &cmd,
                               std::string_view name) noexcept {
  if (cmd.name == name)
    return true;
  for (const std::string_view alias : cmd.aliases) {
    if (alias == name)
      return true;
  }
  return false;
}

consteval bool level_unique(std::span<const command> cmds) {
  for (std::size_t i = 0; i < cmds.size(); ++i) {
    for (std::size_t j = i + 1; j < cmds.size(); ++j) {
      if (cmds[i].name == cmds[j].name)
        return false;
      for (const std::string_view alias : cmds[i].aliases) {
        if (alias == cmds[j].name)
          return false;
        for (const std::string_view other : cmds[j].aliases) {
          if (alias == other)
            return false;
        }
      }
      for (const std::string_view alias : cmds[j].aliases) {
        if (alias == cmds[i].name)
          return false;
      }
    }
    for (const std::string_view alias : cmds[i].aliases) {
      if (alias == cmds[i].name)
        return false;
    }
  }
  return true;
}

consteval bool commands_valid_recursive(std::span<const command> cmds) {
  if (!level_unique(cmds))
    return false;
  for (const command &cmd : cmds) {
    if (!name_valid(cmd.name))
      return false;
    if (cmd.name == reserved_help || cmd.name == reserved_version)
      return false;
    if (!aliases_valid(cmd.aliases))
      return false;
    if (!options_valid(cmd.options))
      return false;
    if (!positionals_valid(cmd.positionals))
      return false;
    // Intermediate nodes with subcommands may omit a handler (they dispatch
    // to children); leaf commands must have one.
    if (cmd.subcommands.empty() && cmd.handler == nullptr)
      return false;
    // Subcommands and positionals are mutually exclusive: once a command
    // branches, remaining words are subcommand names, not positionals.
    if (!cmd.subcommands.empty() && !cmd.positionals.empty())
      return false;
    if (!commands_valid_recursive(cmd.subcommands))
      return false;
  }
  return true;
}

template <cli_config C> consteval bool names_valid() {
  for (const command &cmd : C::commands) {
    if (!name_valid(cmd.name))
      return false;
    for (const std::string_view alias : cmd.aliases) {
      if (!name_valid(alias))
        return false;
    }
  }
  // Recurse into subcommands.
  for (const command &cmd : C::commands) {
    // Use a helper span over the subcommands.
    std::span<const command> subs = cmd.subcommands;
    for (const command &sub : subs) {
      if (!name_valid(sub.name))
        return false;
    }
  }
  return true;
}

template <cli_config C> consteval bool handlers_set() {
  // Full recursive check lives in commands_valid_recursive(); keep this as a
  // shallow alias for the static_assert message.
  for (const command &cmd : C::commands) {
    if (cmd.subcommands.empty() && cmd.handler == nullptr)
      return false;
  }
  return true;
}

template <cli_config C> consteval bool names_unique() {
  if (!level_unique(C::commands))
    return false;
  for (const command &cmd : C::commands) {
    if (!level_unique(cmd.subcommands))
      return false;
  }
  return true;
}

template <cli_config C> consteval bool no_reserved_names() {
  for (const command &cmd : C::commands) {
    if (cmd.name == reserved_help || cmd.name == reserved_version)
      return false;
    for (const std::string_view alias : cmd.aliases) {
      if (alias == reserved_help || alias == reserved_version)
        return false;
    }
    for (const command &sub : cmd.subcommands) {
      if (sub.name == reserved_help || sub.name == reserved_version)
        return false;
      for (const std::string_view alias : sub.aliases) {
        if (alias == reserved_help || alias == reserved_version)
          return false;
      }
    }
  }
  return true;
}

consteval bool options_valid_recursive(std::span<const command> cmds) {
  for (const command &cmd : cmds) {
    if (!options_valid(cmd.options))
      return false;
    if (!options_valid_recursive(cmd.subcommands))
      return false;
  }
  return true;
}

template <cli_config C> consteval bool options_valid_all() {
  return options_valid_recursive(C::commands);
}

consteval bool positionals_valid_recursive(std::span<const command> cmds) {
  for (const command &cmd : cmds) {
    if (!positionals_valid(cmd.positionals))
      return false;
    if (!positionals_valid_recursive(cmd.subcommands))
      return false;
  }
  return true;
}

template <cli_config C> consteval bool positionals_valid_all() {
  return positionals_valid_recursive(C::commands);
}

template <cli_config C> consteval bool tree_valid() {
  return commands_valid_recursive(C::commands);
}

template <cli_config C> constexpr help_style help_style_of() {
  if constexpr (has_help_style<C>)
    return C::help;
  else
    return help_style{};
}

template <cli_config C> constexpr std::string_view version_of() {
  if constexpr (has_version<C>)
    return C::version;
  else
    return {};
}

template <cli_config C> consteval auto make_command_table() {
  std::array<command, command_count_v<C>> table{};
  std::ranges::copy(C::commands, table.begin());
  std::ranges::sort(table, {}, &command::name);
  return table;
}

constexpr const command *find_in(std::span<const command> cmds,
                                 std::string_view name) noexcept {
  for (const command &cmd : cmds) {
    if (command_matches(cmd, name))
      return &cmd;
  }
  return nullptr;
}

} // namespace detail

template <cli_config Config = empty_cli_config> class cli {
  static_assert(detail::names_valid<Config>(),
                "petal: command and alias names must be non-empty, contain no "
                "whitespace, and must not start with '-'");
  static_assert(detail::handlers_set<Config>(),
                "petal: every leaf command must have a handler function "
                "(intermediate commands with subcommands may omit it)");
  static_assert(detail::names_unique<Config>(),
                "petal: command and alias names must be unique within each "
                "level (no command/alias collisions)");
  static_assert(detail::no_reserved_names<Config>(),
                "petal: command and alias names must not be reserved words");
  static_assert(detail::options_valid_all<Config>(),
                "petal: option specs must have valid, unique names; 'help', "
                "'version', '-h', and '-V' are reserved; required implies a "
                "value; counted and value are exclusive; negatable flags "
                "cannot take values or repeat");
  static_assert(detail::positionals_valid_all<Config>(),
                "petal: positional specs must be named and unique, required "
                "must come before optional, and variadic must be last");
  static_assert(detail::tree_valid<Config>(),
                "petal: subcommand trees must be valid (unique names/aliases "
                "per level, no reserved names, leaf handlers set, no "
                "positionals on branching commands)");

public:
  static constexpr int exit_ok = petal::exit_ok;
  static constexpr int exit_usage = petal::exit_usage;

  static constexpr std::size_t command_count() noexcept {
    return detail::command_count_v<Config>;
  }

  static constexpr const auto &commands() noexcept { return Config::commands; }

  static constexpr std::string_view version() noexcept {
    return detail::version_of<Config>();
  }

  // constexpr: lookup over the compile-time config (name or alias).
  static constexpr const command *find(std::string_view name) noexcept {
    return detail::find_in(_table, name);
  }

  static constexpr const command *find_sub(const command &cmd,
                                           std::string_view name) noexcept {
    return detail::find_in(cmd.subcommands, name);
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
        std::vector<std::string_view> path(args.begin() + 1, args.end());
        std::string parent{std::string{_program_name()}};
        const command *cmd = find(path.front());
        if (cmd != nullptr) {
          bool ok = true;
          for (std::size_t i = 1; i < path.size(); ++i) {
            parent = _program_prefix_for(parent, cmd->name);
            cmd = find_sub(*cmd, path[i]);
            if (cmd == nullptr) {
              ok = false;
              break;
            }
          }
          if (ok && cmd != nullptr) {
            // `parent` is the path up to the parent; render adds the leaf.
            render_command_help(out, parent, *cmd, _style(), 0);
            return exit_ok;
          }
        }
      }

      print_help(out);
      return exit_ok;
    }

    if (_is_version_request(first)) {
      if (!version().empty()) {
        print_version(out);
        return exit_ok;
      }
      // Reserved but unconfigured: fall through to unknown-command handling
      // so `version` never silently succeeds without a version string.
    }

    const command *cmd = find(first);
    if (!cmd) {
      err << _program_name() << ": unknown command '" << first << "'\n"
          << "Run '" << _program_name() << " help' for usage.\n";
      return exit_usage;
    }

    return _dispatch_command(*cmd, args.subspan(1),
                             std::string{_program_name()}, out, err);
  }

  static void print_help(std::ostream &os) {
    render_help(os, _program_name(), _table, _style(), 0, version());
  }

  static void print_command_help(const command &cmd, std::ostream &os) {
    render_command_help(os, _program_name(), cmd, _style(), 0);
  }

  static void print_version(std::ostream &os) {
    os << _program_name() << ' ' << version() << '\n';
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

  static bool _is_version_request(std::string_view arg) noexcept {
    return arg == detail::reserved_version || arg == "--version" ||
           arg == "-V";
  }

  static std::string _program_prefix_for(const std::string &prefix,
                                         std::string_view sub) {
    std::string out = prefix;
    out += ' ';
    out.append(sub);
    return out;
  }

  [[nodiscard]] static int _dispatch_command(const command &cmd,
                                             args_view args,
                                             const std::string &parent,
                                             std::ostream &out,
                                             std::ostream &err) {
    const std::string full = _program_prefix_for(parent, cmd.name);
    if (!cmd.subcommands.empty()) {
      if (args.empty()) {
        if (cmd.handler != nullptr) {
          parse_result parsed = parse_command(args, cmd);
          if (!parsed) {
            err << full << ": " << parsed.message << "\n"
                << "Run '" << full << " --help' for usage.\n";
            return exit_usage;
          }
          return cmd.handler(*parsed.context);
        }
        render_command_help(err, parent, cmd, _style(), 0);
        return exit_usage;
      }

      const std::string_view first = args.front();
      if (first == detail::reserved_help || first == "-h" ||
          first == "--help") {
        if (args.size() > 1) {
          if (const command *sub = find_sub(cmd, args[1])) {
            render_command_help(out, full, *sub, _style(), 0);
            return exit_ok;
          }
        }
        render_command_help(out, parent, cmd, _style(), 0);
        return exit_ok;
      }

      if (const command *sub = find_sub(cmd, first)) {
        return _dispatch_command(*sub, args.subspan(1), full, out, err);
      }

      // No subcommand match: if the branch has its own handler, parse the
      // remaining words as its options/positionals; otherwise report the
      // valid subcommands.
      if (cmd.handler != nullptr && !first.empty() && first.front() == '-') {
        if (_wants_help(args)) {
          render_command_help(out, parent, cmd, _style(), 0);
          return exit_ok;
        }
        parse_result parsed = parse_command(args, cmd);
        if (!parsed) {
          err << full << ": " << parsed.message << "\n"
              << "Run '" << full << " --help' for usage.\n";
          return exit_usage;
        }
        return cmd.handler(*parsed.context);
      }

      if (cmd.handler != nullptr) {
        // Branch with handler but no positionals: treat stray words as an
        // error from the option parser for a consistent message.
        parse_result parsed = parse_command(args, cmd);
        if (!parsed) {
          err << full << ": " << parsed.message << "\n"
              << "Run '" << full << " --help' for usage.\n";
          return exit_usage;
        }
        return cmd.handler(*parsed.context);
      }

      err << full << ": unknown subcommand '" << first << "'\n"
          << "Run '" << full << " --help' for usage.\n";
      return exit_usage;
    }

    if (_wants_help(args)) {
      render_command_help(out, parent, cmd, _style(), 0);
      return exit_ok;
    }

    parse_result parsed = parse_command(args, cmd);
    if (!parsed) {
      err << full << ": " << parsed.message << "\n"
          << "Run '" << full << " --help' for usage.\n";
      return exit_usage;
    }

    return cmd.handler(*parsed.context);
  }

  static constexpr auto _table = detail::make_command_table<Config>();

  // Config-level constexpr smoke checks (also exercised in tests).
  static_assert(detail::help_style_of<empty_cli_config>().layout ==
                help_layout::auto_);
  static_assert(detail::version_of<empty_cli_config>().empty());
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
