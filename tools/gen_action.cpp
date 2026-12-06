#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <orchard/dot.hpp>

namespace {

using namespace orchard::dot;

constexpr std::string_view cli_schema = R"PETAL_CLI_SCHEMA(
name: string {
  min_length = 1;
}
namespace: string?;
description: string?;
version: string?;

help: table? {
  layout: string? {
    one_of = ["vertical", "horizontal", "auto"];
  }
  max_width: int? {
    min = 0;
  }
  indent: int? {
    min = 0;
  }
  column_gap: int? {
    min = 0;
  }
  show_defaults: bool?;
}

commands: list {
  of = "table";
  min_items = 1;

  name: string {
    min_length = 1;
  }
  description: string?;
  handler: string?;
  usage: string?;
  epilog: string?;

  aliases: list? {
    of = "string";
  }

  subcommands: list? {
    of = "table";
    allow_unknown = true;
  }

  options: list? {
    of = "table";

    long: string {
      min_length = 1;
    }
    short: string? {
      max_length = 1;
    }
    description: string?;
    value_name: string?;
    default: string?;
    takes_value: bool?;
    repeatable: bool?;
    counted: bool?;
    negatable: bool?;
    required: bool?;
    hidden: bool?;
  }

  positionals: list? {
    of = "table";

    name: string {
      min_length = 1;
    }
    description: string?;
    required: bool?;
    variadic: bool?;
  }
}
)PETAL_CLI_SCHEMA";

struct option_spec {
  std::string long_name;
  char short_name{};
  std::string description;
  std::string value_name;
  std::string default_value;
  bool takes_value{};
  bool repeatable{};
  bool counted{};
  bool negatable{};
  bool required{};
  bool hidden{};
};

struct positional_spec {
  std::string name;
  std::string description;
  bool required{};
  bool variadic{};
};

struct command_spec {
  std::string name;
  std::string description;
  std::string handler;
  bool explicit_handler{false};
  std::string usage;
  std::string epilog;
  std::string symbol;
  std::vector<std::string> aliases;
  std::vector<command_spec> subcommands;
  std::vector<option_spec> options;
  std::vector<positional_spec> positionals;
};

struct cli_spec {
  std::string name;
  std::string namespace_name;
  std::string version;
  std::string layout{"auto"};
  std::size_t max_width{0};
  std::size_t indent{2};
  std::size_t column_gap{2};
  bool show_defaults{true};
  std::vector<command_spec> commands;
};

struct build_result {
  cli_spec spec;
  diagnostics errors;
};

std::string get_string(const table &tbl, std::string_view key,
                       std::string fallback = {}) {
  if (const value *v = tbl.get(key)) {
    if (const auto *text = v->as_string())
      return *text;
  }

  return fallback;
}

bool get_bool(const table &tbl, std::string_view key, bool fallback = false) {
  if (const value *v = tbl.get(key)) {
    if (const auto *flag = v->as_bool())
      return *flag;
  }

  return fallback;
}

std::int64_t get_int(const table &tbl, std::string_view key,
                     std::int64_t fallback = 0) {
  if (const value *v = tbl.get(key)) {
    if (const auto *number = v->as_int())
      return *number;
  }

  return fallback;
}

bool is_identifier(std::string_view text) {
  if (text.empty())
    return false;

  const auto is_start = [](unsigned char ch) {
    return std::isalpha(ch) != 0 || ch == '_';
  };
  const auto is_continue = [](unsigned char ch) {
    return std::isalnum(ch) != 0 || ch == '_';
  };

  if (!is_start(static_cast<unsigned char>(text.front())))
    return false;

  return std::all_of(text.begin() + 1, text.end(), [&](char ch) {
    return is_continue(static_cast<unsigned char>(ch));
  });
}

bool is_keyword(std::string_view text) {
  static constexpr auto keywords = std::to_array<std::string_view>({
      "alignas",          "alignof",      "and",           "and_eq",
      "asm",              "auto",         "bitand",        "bitor",
      "bool",             "break",        "case",          "catch",
      "char",             "char8_t",      "char16_t",      "char32_t",
      "class",            "compl",        "concept",       "const",
      "consteval",        "constexpr",    "constinit",     "const_cast",
      "continue",         "co_await",     "co_return",     "co_yield",
      "decltype",         "default",      "delete",        "do",
      "double",           "dynamic_cast", "else",          "enum",
      "explicit",         "export",       "extern",        "false",
      "float",            "for",          "friend",        "goto",
      "if",               "inline",       "int",           "long",
      "mutable",          "namespace",    "new",           "noexcept",
      "not",              "not_eq",       "nullptr",       "operator",
      "or",               "or_eq",        "private",       "protected",
      "public",           "register",     "reinterpret_cast", "requires",
      "return",           "short",        "signed",        "sizeof",
      "static",           "static_assert", "static_cast",  "struct",
      "switch",           "template",     "this",          "thread_local",
      "throw",            "true",         "try",           "typedef",
      "typeid",           "typename",     "union",         "unsigned",
      "using",            "virtual",      "void",          "volatile",
      "wchar_t",          "while",        "xor",           "xor_eq",
  });

  for (const std::string_view keyword : keywords) {
    if (keyword == text)
      return true;
  }

  return false;
}

bool valid_name(std::string_view name) {
  if (name.empty() || name.front() == '-')
    return false;

  for (const char ch : name) {
    if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '=')
      return false;
  }

  return true;
}

bool valid_short(char name) {
  const auto ch = static_cast<unsigned char>(name);
  return ch >= 0x21U && ch <= 0x7EU && name != '-' && name != '=';
}

std::string sanitize_identifier(std::string_view text) {
  std::string out;
  out.reserve(text.size());

  for (const char ch : text) {
    const auto byte = static_cast<unsigned char>(ch);
    if ((std::isalnum(byte) != 0) || ch == '_')
      out.push_back(ch);
    else
      out.push_back('_');
  }

  if (out.empty())
    out = "command";

  if (out.front() >= '0' && out.front() <= '9')
    out.insert(out.begin(), '_');

  return out;
}

std::string unique_name(std::string base, std::set<std::string> &used) {
  const std::string stem = std::move(base);
  std::string candidate = stem;

  for (std::size_t suffix = 2; !used.insert(candidate).second; ++suffix)
    candidate = stem + "_" + std::to_string(suffix);

  return candidate;
}

void add_error(diagnostics &errors, source_span span, std::string message) {
  errors.push_back(
      make_error(diag_code::invalid_schema, span, std::move(message)));
}

std::string cpp_string(std::string_view text) {
  std::string out{"\""};

  for (const char ch : text) {
    switch (ch) {
    case '\\':
      out += "\\\\";
      break;
    case '"':
      out += "\\\"";
      break;
    case '\n':
      out += "\\n";
      break;
    case '\r':
      out += "\\r";
      break;
    case '\t':
      out += "\\t";
      break;
    default:
      if (static_cast<unsigned char>(ch) < 0x20U ||
          static_cast<unsigned char>(ch) == 0x7FU) {
        char escaped[8];
        std::snprintf(escaped, sizeof(escaped), "\\%03o",
                      static_cast<unsigned>(static_cast<unsigned char>(ch)));
        out += escaped;
      } else {
        out.push_back(ch);
      }
      break;
    }
  }

  out += '"';
  return out;
}

std::string cpp_char(char ch) {
  switch (ch) {
  case '\'':
    return "'\\''";
  case '\\':
    return "'\\\\'";
  case '\n':
    return "'\\n'";
  case '\r':
    return "'\\r'";
  case '\t':
    return "'\\t'";
  default:
    return "'" + std::string(1, ch) + "'";
  }
}

std::string_view layout_name(std::string_view layout) {
  if (layout == "vertical")
    return "petal::help_layout::vertical";
  if (layout == "horizontal")
    return "petal::help_layout::horizontal";
  return "petal::help_layout::auto_";
}

std::string option_flags(const option_spec &opt) {
  std::vector<std::string_view> flags;

  if (opt.takes_value)
    flags.push_back("petal::option_flag::takes_value");
  if (opt.repeatable)
    flags.push_back("petal::option_flag::repeatable");
  if (opt.counted)
    flags.push_back("petal::option_flag::counted");
  if (opt.negatable)
    flags.push_back("petal::option_flag::negatable");
  if (opt.required)
    flags.push_back("petal::option_flag::required");
  if (opt.hidden)
    flags.push_back("petal::option_flag::hidden");

  if (flags.empty())
    return "petal::option_flag::none";

  std::string out;
  for (std::size_t i = 0; i < flags.size(); ++i) {
    if (i != 0)
      out += " |\n                ";
    out += flags[i];
  }

  return out;
}


std::vector<std::string> get_string_list(const table &tbl, std::string_view key) {
  std::vector<std::string> out;
  if (const value *v = tbl.get(key)) {
    if (const auto *list = v->as_list()) {
      for (const value &item : *list) {
        if (const auto *text = item.as_string())
          out.push_back(*text);
      }
    }
  }
  return out;
}

command_spec parse_command_table(const table &command_table, const value &command_value,
                                 diagnostics &errors, std::set<std::string> &command_names,
                                 std::set<std::string> &alias_names,
                                 std::set<std::string> &symbol_bases,
                                 std::set<std::string> &default_handlers,
                                 int depth);

command_spec parse_command_table(const table &command_table, const value &command_value,
                                 diagnostics &errors, std::set<std::string> &command_names,
                                 std::set<std::string> &alias_names,
                                 std::set<std::string> &symbol_bases,
                                 std::set<std::string> &default_handlers,
                                 int depth) {
  command_spec command;
  command.name = get_string(command_table, "name");
  command.description = get_string(command_table, "description");
  command.usage = get_string(command_table, "usage");
  command.epilog = get_string(command_table, "epilog");
  command.aliases = get_string_list(command_table, "aliases");

  if (depth > 8) {
    add_error(errors, command_value.span(), "subcommand nesting too deep in '" + command.name + "'");
    return command;
  }

  if (!valid_name(command.name)) {
    add_error(errors, command_value.span(), "command name '" + command.name + "' is invalid");
  }
  if (command.name == "help" || command.name == "version") {
    add_error(errors, command_value.span(), "command name '" + command.name + "' is reserved");
  }
  if (!command_names.insert(command.name).second) {
    add_error(errors, command_value.span(), "duplicate command '" + command.name + "'");
  }
  for (const std::string &alias : command.aliases) {
    if (!valid_name(alias)) {
      add_error(errors, command_value.span(), "alias '" + alias + "' is invalid");
    }
    if (alias == "help" || alias == "version") {
      add_error(errors, command_value.span(), "alias '" + alias + "' is reserved");
    }
    if (alias == command.name) {
      add_error(errors, command_value.span(), "alias '" + alias + "' duplicates its command");
    }
    if (!alias_names.insert(alias).second || command_names.count(alias) != 0) {
      add_error(errors, command_value.span(), "duplicate alias '" + alias + "'");
    }
  }

  const std::string explicit_handler = get_string(command_table, "handler");
  if (!explicit_handler.empty()) {
    command.handler = explicit_handler;
    command.explicit_handler = true;
    if (!is_identifier(command.handler) || is_keyword(command.handler)) {
      add_error(errors, command_value.span(), "handler '" + command.handler + "' is not a valid C++ identifier");
    } else if (command.handler == "config" || command.handler == "app" || command.handler == "run") {
      add_error(errors, command_value.span(), "handler name '" + command.handler + "' is reserved");
    }
    default_handlers.insert(command.handler);
  }

  command.symbol = unique_name(sanitize_identifier(command.name.empty() ? "cmd" : command.name), symbol_bases);

  // Subcommands (recursive).
  if (const value *subs_value = command_table.get("subcommands"); subs_value != nullptr) {
    if (const value_list *subs = subs_value->as_list(); subs != nullptr) {
      std::set<std::string> sub_names;
      std::set<std::string> sub_aliases;
      for (const value &sub_value : *subs) {
        const table *sub_table = sub_value.as_table();
        if (sub_table == nullptr) continue;
        command_spec sub = parse_command_table(*sub_table, sub_value, errors, sub_names, sub_aliases, symbol_bases, default_handlers, depth + 1);
        command.subcommands.push_back(std::move(sub));
      }
      // Merge child names into sibling scope check done per-level via sub_names/sub_aliases.
      for (const auto &s : command.subcommands) {
        (void)s;
      }
    }
  }

  if (!command.subcommands.empty() && command.explicit_handler == false) {
    // Branching node without explicit handler: no handler (nullptr).
    command.handler.clear();
  } else if (command.explicit_handler == false) {
    command.handler = unique_name("cmd_" + sanitize_identifier(command.name), default_handlers);
  }

  std::set<std::string> long_names;
  std::set<char> short_names;
  if (const value *options_value = command_table.get("options"); options_value != nullptr) {
    if (const value_list *options = options_value->as_list(); options != nullptr) {
      for (const value &option_value : *options) {
        const table *option_table = option_value.as_table();
        if (option_table == nullptr) continue;
        option_spec option;
        option.long_name = get_string(*option_table, "long");
        option.description = get_string(*option_table, "description");
        option.value_name = get_string(*option_table, "value_name");
        option.default_value = get_string(*option_table, "default");
        option.takes_value = get_bool(*option_table, "takes_value");
        option.repeatable = get_bool(*option_table, "repeatable");
        option.counted = get_bool(*option_table, "counted");
        option.negatable = get_bool(*option_table, "negatable");
        option.required = get_bool(*option_table, "required");
        option.hidden = get_bool(*option_table, "hidden");
        if (option.negatable && option.default_value.empty()) option.default_value = "true";
        const std::string short_name = get_string(*option_table, "short");
        if (short_name.size() == 1) option.short_name = short_name.front();
        else if (!short_name.empty()) add_error(errors, option_value.span(), "option short name must be exactly one character");
        if (!valid_name(option.long_name)) add_error(errors, option_value.span(), "option name '" + option.long_name + "' is invalid");
        if (!long_names.insert(option.long_name).second) add_error(errors, option_value.span(), "duplicate option '--" + option.long_name + "' in command '" + command.name + "'");
        if (option.long_name == "help" || option.long_name == "version") add_error(errors, option_value.span(), "option name '--" + option.long_name + "' is reserved");
        if (option.short_name != '\0') {
          if (!valid_short(option.short_name)) add_error(errors, option_value.span(), "option short name is not a printable character");
          else if (option.short_name == 'h' || option.short_name == 'V') add_error(errors, option_value.span(), std::string{"option short name '-"} + option.short_name + "' is reserved");
          else if (!short_names.insert(option.short_name).second) add_error(errors, option_value.span(), std::string{"duplicate short option '-"} + option.short_name + "'");
        }
        if (option.required && !option.takes_value) add_error(errors, option_value.span(), "required option '--" + option.long_name + "' must take a value");
        if (option.counted && option.takes_value) add_error(errors, option_value.span(), "counted option '--" + option.long_name + "' cannot take a value");
        if (option.negatable && (option.takes_value || option.counted || option.repeatable)) add_error(errors, option_value.span(), "negatable option '--" + option.long_name + "' cannot take a value, be counted, or repeat");
        command.options.push_back(std::move(option));
      }
    }
  }

  std::set<std::string> positional_names;
  bool seen_optional = false;
  if (!command.subcommands.empty() && command_table.get("positionals") != nullptr) {
    if (const auto *pl = command_table.get("positionals")->as_list(); pl != nullptr && !pl->empty()) {
      add_error(errors, command_value.span(), "command '" + command.name + "' cannot have both subcommands and positionals");
    }
  }
  if (const value *positionals_value = command_table.get("positionals"); positionals_value != nullptr) {
    if (const value_list *positionals = positionals_value->as_list(); positionals != nullptr) {
      for (std::size_t index = 0; index < positionals->size(); ++index) {
        const value &positional_value = (*positionals)[index];
        const table *positional_table = positional_value.as_table();
        if (positional_table == nullptr) continue;
        positional_spec positional;
        positional.name = get_string(*positional_table, "name");
        positional.description = get_string(*positional_table, "description");
        positional.required = get_bool(*positional_table, "required");
        positional.variadic = get_bool(*positional_table, "variadic");
        if (!valid_name(positional.name)) add_error(errors, positional_value.span(), "positional name '" + positional.name + "' is invalid");
        if (!positional_names.insert(positional.name).second) add_error(errors, positional_value.span(), "duplicate positional '" + positional.name + "' in command '" + command.name + "'");
        if (positional.variadic && index + 1 != positionals->size()) add_error(errors, positional_value.span(), "variadic positional '" + positional.name + "' must be last");
        if (!positional.required) seen_optional = true;
        else if (seen_optional) add_error(errors, positional_value.span(), "required positional '" + positional.name + "' cannot follow an optional positional");
        command.positionals.push_back(std::move(positional));
      }
    }
  }
  return command;
}

build_result build_spec(const value &doc, std::string_view namespace_override) {

  build_result result;

  const table *root = doc.as_table();
  if (root == nullptr) {
    add_error(result.errors, doc.span(), "CLI spec root must be a table");
    return result;
  }

  result.spec.name = get_string(*root, "name");

  if (const value *help_value = root->get("help"); help_value != nullptr) {
    if (const table *help = help_value->as_table(); help != nullptr) {
      result.spec.layout = get_string(*help, "layout", "auto");
      result.spec.max_width = static_cast<std::size_t>(
          std::max<std::int64_t>(0, get_int(*help, "max_width", 0)));
      result.spec.indent = static_cast<std::size_t>(
          std::max<std::int64_t>(0, get_int(*help, "indent", 2)));
      result.spec.column_gap = static_cast<std::size_t>(
          std::max<std::int64_t>(0, get_int(*help, "column_gap", 2)));
      result.spec.show_defaults = get_bool(*help, "show_defaults", true);
    }
  }

  if (!namespace_override.empty()) {
    result.spec.namespace_name = std::string{namespace_override};
    if (!is_identifier(result.spec.namespace_name) ||
        is_keyword(result.spec.namespace_name)) {
      add_error(result.errors, doc.span(),
                "namespace '" + result.spec.namespace_name +
                    "' is not a valid C++ identifier");
    }
  } else {
    const std::string namespace_field = get_string(*root, "namespace");
    if (!namespace_field.empty()) {
      result.spec.namespace_name = namespace_field;
      if (!is_identifier(result.spec.namespace_name) ||
          is_keyword(result.spec.namespace_name)) {
        const value *namespace_value = root->get("namespace");
        add_error(result.errors,
                  namespace_value != nullptr ? namespace_value->span()
                                             : doc.span(),
                  "namespace '" + result.spec.namespace_name +
                      "' is not a valid C++ identifier");
      }
    } else {
      result.spec.namespace_name =
          sanitize_identifier(result.spec.name) + "_cli";
    }
  }

  result.spec.version = get_string(*root, "version");

  const value *commands_value = root->get("commands");
  const value_list *commands =
      commands_value != nullptr ? commands_value->as_list() : nullptr;
  if (commands == nullptr) {
    add_error(result.errors, doc.span(), "commands must be a list of tables");
    return result;
  }

  std::set<std::string> command_names;
  std::set<std::string> alias_names;
  std::set<std::string> symbol_bases;
  std::set<std::string> default_handlers;

  for (const value &command_value : *commands) {
    const table *command_table = command_value.as_table();
    if (command_table == nullptr)
      continue;
    command_spec command = parse_command_table(*command_table, command_value,
        result.errors, command_names, alias_names, symbol_bases,
        default_handlers, 0);
    result.spec.commands.push_back(std::move(command));
  }

  // Top-level alias/name collisions across levels are checked per-level in
  // parse_command_table; also reject a top-level alias colliding with a
  // top-level command name (handled there via shared sets).
  return result;
}

void emit_option(std::ostream &out, const option_spec &opt) {
  out << "    {.long_name = " << cpp_string(opt.long_name);

  if (opt.short_name != '\0')
    out << ",\n     .short_name = " << cpp_char(opt.short_name);

  if (!opt.description.empty())
    out << ",\n     .description = " << cpp_string(opt.description);

  if (!opt.value_name.empty())
    out << ",\n     .value_name = " << cpp_string(opt.value_name);

  if (!opt.default_value.empty())
    out << ",\n     .default_value = " << cpp_string(opt.default_value);

  out << ",\n     .flags = " << option_flags(opt) << "},\n";
}

void emit_positional(std::ostream &out, const positional_spec &positional) {
  out << "    {.name = " << cpp_string(positional.name);

  if (!positional.description.empty())
    out << ",\n     .description = " << cpp_string(positional.description);

  if (positional.required)
    out << ",\n     .required = true";

  if (positional.variadic)
    out << ",\n     .variadic = true";

  out << "},\n";
}

void collect_handlers(const command_spec &command, std::set<std::string> &seen, std::vector<std::string> &ordered) {
  if (!command.handler.empty() && seen.insert(command.handler).second)
    ordered.push_back(command.handler);
  for (const auto &sub : command.subcommands)
    collect_handlers(sub, seen, ordered);
}

void emit_command_arrays(std::ostringstream &out, const command_spec &command) {
  for (const auto &sub : command.subcommands)
    emit_command_arrays(out, sub);
  if (!command.aliases.empty()) {
    out << "inline constexpr std::array<std::string_view, " << command.aliases.size() << "> " << command.symbol << "_aliases{{";
    for (std::size_t i = 0; i < command.aliases.size(); ++i) {
      if (i != 0) out << ", ";
      out << cpp_string(command.aliases[i]);
    }
    out << "}};\n\n";
  }
  if (!command.options.empty()) {
    out << "inline constexpr std::array<petal::option, " << command.options.size() << "> " << command.symbol << "_options{{\n";
    for (const option_spec &option : command.options)
      emit_option(out, option);
    out << "}};\n\n";
  }
  if (!command.positionals.empty()) {
    out << "inline constexpr std::array<petal::positional, " << command.positionals.size() << "> " << command.symbol << "_positionals{{\n";
    for (const positional_spec &positional : command.positionals)
      emit_positional(out, positional);
    out << "}};\n\n";
  }
  if (!command.subcommands.empty()) {
    out << "inline constexpr std::array<petal::command, " << command.subcommands.size() << "> " << command.symbol << "_subs{{\n";
    for (const auto &sub : command.subcommands) {
      out << "      {.name = " << cpp_string(sub.name);
      if (!sub.description.empty()) out << ",\n       .description = " << cpp_string(sub.description);
      if (!sub.aliases.empty()) out << ",\n       .aliases = " << sub.symbol << "_aliases";
      if (!sub.options.empty()) out << ",\n       .options = " << sub.symbol << "_options";
      if (!sub.positionals.empty()) out << ",\n       .positionals = " << sub.symbol << "_positionals";
      if (!sub.subcommands.empty()) out << ",\n       .subcommands = " << sub.symbol << "_subs";
      if (!sub.usage.empty()) out << ",\n       .usage = " << cpp_string(sub.usage);
      if (!sub.epilog.empty()) out << ",\n       .epilog = " << cpp_string(sub.epilog);
      if (!sub.handler.empty()) out << ",\n       .handler = &" << sub.handler;
      else out << ",\n       .handler = nullptr";
      out << "},\n";
    }
    out << "}};\n\n";
  }
}

std::string emit_header(const cli_spec &spec, std::string_view source_name) {
  std::ostringstream out;

  out << "// Generated by petal-gen from " << source_name
      << ". Do not edit.\n"
      << "#pragma once\n\n"
      << "#include <array>\n"
      << "#include <string_view>\n"
      << "#include <petal/petal.hpp>\n\n"
      << "namespace " << spec.namespace_name << " {\n\n";

  {
    std::set<std::string> seen;
    std::vector<std::string> ordered;
    for (const command_spec &command : spec.commands)
      collect_handlers(command, seen, ordered);
    for (const std::string &h : ordered)
      out << "int " << h << "(const petal::command_context &);\n";
  }
  out << '\n';

  for (const command_spec &command : spec.commands)
    emit_command_arrays(out, command);

  out << "struct config {\n"
      << "  static constexpr std::string_view name = " << cpp_string(spec.name)
      << ";\n";
  if (!spec.version.empty())
    out << "  static constexpr std::string_view version = " << cpp_string(spec.version) << ";\n";
  out << "  static constexpr petal::help_style help{\n"
      << "      .layout = " << layout_name(spec.layout) << ",\n"
      << "      .max_width = " << spec.max_width << ",\n"
      << "      .indent = " << spec.indent << ",\n"
      << "      .column_gap = " << spec.column_gap << ",\n"
      << "      .show_defaults = " << (spec.show_defaults ? "true" : "false")
      << ",\n"
      << "  };\n"
      << "  static constexpr std::array<petal::command, "
      << spec.commands.size() << "> commands{{\n";

  for (const command_spec &command : spec.commands) {
    out << "      {.name = " << cpp_string(command.name);
    if (!command.description.empty())
      out << ",\n       .description = " << cpp_string(command.description);
    if (!command.aliases.empty())
      out << ",\n       .aliases = " << command.symbol << "_aliases";
    if (!command.options.empty())
      out << ",\n       .options = " << command.symbol << "_options";
    if (!command.positionals.empty())
      out << ",\n       .positionals = " << command.symbol << "_positionals";
    if (!command.subcommands.empty())
      out << ",\n       .subcommands = " << command.symbol << "_subs";
    if (!command.usage.empty())
      out << ",\n       .usage = " << cpp_string(command.usage);
    if (!command.epilog.empty())
      out << ",\n       .epilog = " << cpp_string(command.epilog);
    if (!command.handler.empty())
      out << ",\n       .handler = &" << command.handler;
    else
      out << ",\n       .handler = nullptr";
    out << "},\n";
  }

  out << "  }};\n"
      << "};\n\n"
      << "using app = petal::cli<config>;\n\n"
      << "inline int run(int argc, char **argv) { return app::run(argc, argv); "
         "}\n\n"
      << "} // namespace " << spec.namespace_name << '\n';

  return out.str();
}

int usage(std::ostream &out, std::string_view prog) {
  out << "usage: " << prog << " <spec.cli.orchard> [-o <output.hpp>] "
         "[--namespace <name>]\n";
  return 2;
}

} // namespace

namespace petal_tooling {

int run_gen(std::string input, std::string output,
            std::string namespace_override, std::string_view prog,
            std::ostream &out, std::ostream &err) {
  if (input.empty()) {
    err << prog << ": missing input spec\n";
    return usage(err, prog);
  }

  if (output.empty()) {
    std::filesystem::path path{input};
    path.replace_extension(".hpp");
    output = path.string();
  }

  source_map map;

  // `@cli` selects petal's embedded CLI schema through dotorchard's
  // custom-directive hook. Any other tag is declined, which fails the
  // load with `unresolved_directive`.
  const custom_directive_resolver resolve_cli =
      [&map](std::string_view tag,
             const file_path &) -> std::expected<std::optional<schema>,
                                                 diagnostics> {
        if (tag != "cli")
          return std::nullopt;
        auto parsed =
            parse_schema(map, "<petal-cli-schema>", std::string{cli_schema});
        if (!parsed)
          return std::unexpected(std::move(parsed.error()));
        return std::optional<schema>{std::move(*parsed)};
      };

  auto document = load(map, file_path{input}, resolve_cli);
  if (!document) {
    err << render_all(document.error(), map);
    return 1;
  }

  // `load()` also accepts `@schema` (another file), `@no-schema` (no
  // validation at all), and the sibling convention. None of those
  // validate against the CLI schema, so require `@cli` explicitly rather
  // than generating from an unchecked or wrongly-checked document.
  if (document->directive.kind != schema_directive_kind::custom ||
      document->directive.tag != "cli") {
    err << prog << ": '" << input
              << "' must start with '@cli' to select the CLI schema\n";
    return 1;
  }

  build_result built =
      build_spec(document->contents.root(), namespace_override);
  if (!built.errors.empty()) {
    err << render_all(built.errors, map);
    return 1;
  }

  const std::string source_name =
      std::filesystem::path{input}.filename().string();
  const std::string header = emit_header(built.spec, source_name);

  if (output == "-") {
    out << header;
    return 0;
  }

  std::ofstream file{output, std::ios::binary};
  if (!file) {
    err << prog << ": cannot open '" << output << "' for writing\n";
    return 1;
  }

  file << header;
  if (!file) {
    err << prog << ": failed to write '" << output << "'\n";
    return 1;
  }

  return 0;
}

} // namespace petal_tooling
