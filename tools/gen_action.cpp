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

#include "diagnostics.hpp"
#include "gen_action.hpp"

// Typed extraction model for `load_model_all<T>()`.
//
// The pinned dotorchard exposes a stable `load_model`/`load_model_all`
// pipeline (pipeline.hpp: `loaded_model<T>` with model/warnings/
// directive, plus a custom-directive-resolver overload), and its
// `table_reader` conversion is plain-value only: converted structs carry
// no source spans. Petal's semantic validation needs a span per value
// (tightened diagnostics point at the offending name/handler/alias), so
// these raw structs carry a `source_span` beside every semantically
// checked field. The `from_value(tag<T>)` overloads below — found by ADL
// in this namespace, the pattern dotorchard's convert.hpp documents —
// walk each table once, convert through orchard's own `from_value`
// machinery (`table_reader`), and record the spans as they go.
namespace petal_tooling::model {

using orchard::dot::convert_result;
using orchard::dot::source_span;
using orchard::dot::table_reader;
using orchard::dot::tag;
using orchard::dot::value;

struct raw_option {
  std::string long_name;
  std::string short_text;
  std::string description;
  std::string value_name;
  std::string default_value;
  bool takes_value{};
  bool repeatable{};
  bool counted{};
  bool negatable{};
  bool required{};
  bool hidden{};
  source_span span{};
  source_span long_span{};
  source_span short_span{};
};

struct raw_positional {
  std::string name;
  std::string description;
  bool required{};
  bool variadic{};
  source_span span{};
  source_span name_span{};
};

struct raw_command {
  std::string name;
  std::string description;
  std::string handler;
  std::string usage;
  std::string epilog;
  std::vector<std::pair<std::string, source_span>> aliases;
  std::vector<raw_command> subcommands;
  std::vector<raw_option> options;
  std::vector<raw_positional> positionals;
  source_span span{};
  source_span name_span{};
  source_span handler_span{};
  source_span aliases_span{};
  source_span positionals_span{};
  bool has_positionals{false};
};

struct raw_help {
  std::string layout{"auto"};
  std::int64_t max_width{0};
  std::int64_t indent{2};
  std::int64_t column_gap{2};
  bool show_defaults{true};
};

struct raw_cli {
  std::string name;
  std::string namespace_name;
  std::string description;
  std::string version;
  std::optional<raw_help> help;
  std::vector<raw_command> commands;
  source_span span{};
  source_span name_span{};
  source_span namespace_span{};
  bool has_namespace{false};
};

namespace detail {

inline source_span field_span(const value &table_value, std::string_view key) {
  const orchard::dot::table *tbl = table_value.as_table();
  if (tbl == nullptr)
    return orchard::dot::no_span;
  const value *field = tbl->get(key);
  return field != nullptr ? field->span() : orchard::dot::no_span;
}

inline bool has_field(const value &table_value, std::string_view key) {
  const orchard::dot::table *tbl = table_value.as_table();
  return tbl != nullptr && tbl->get(key) != nullptr;
}

} // namespace detail

inline convert_result<raw_option> from_value(tag<raw_option>, const value &v) {
  table_reader reader(v);
  raw_option out;
  out.span = v.span();
  reader.optional("long", out.long_name)
      .optional("short", out.short_text)
      .optional("description", out.description)
      .optional("value_name", out.value_name)
      .optional("default", out.default_value)
      .optional("takes_value", out.takes_value)
      .optional("repeatable", out.repeatable)
      .optional("counted", out.counted)
      .optional("negatable", out.negatable)
      .optional("required", out.required)
      .optional("hidden", out.hidden);
  out.long_span = detail::field_span(v, "long");
  out.short_span = detail::field_span(v, "short");
  return reader.finish(std::move(out));
}

inline convert_result<raw_positional> from_value(tag<raw_positional>,
                                                 const value &v) {
  table_reader reader(v);
  raw_positional out;
  out.span = v.span();
  reader.optional("name", out.name)
      .optional("description", out.description)
      .optional("required", out.required)
      .optional("variadic", out.variadic);
  out.name_span = detail::field_span(v, "name");
  return reader.finish(std::move(out));
}

inline convert_result<raw_command> from_value(tag<raw_command>,
                                              const value &v) {
  table_reader reader(v);
  // Mirrors the schema: `subcommands` items allow unknown keys.
  reader.allow_unknown();
  raw_command out;
  out.span = v.span();
  std::vector<std::string> alias_names;
  reader.optional("name", out.name)
      .optional("description", out.description)
      .optional("handler", out.handler)
      .optional("usage", out.usage)
      .optional("epilog", out.epilog)
      .optional("aliases", alias_names)
      .optional("subcommands", out.subcommands)
      .optional("options", out.options)
      .optional("positionals", out.positionals);

  out.name_span = detail::field_span(v, "name");
  out.handler_span = detail::field_span(v, "handler");
  out.has_positionals = detail::has_field(v, "positionals");
  out.positionals_span = detail::field_span(v, "positionals");

  // Pair each alias string with its own value span for tight errors.
  const orchard::dot::table *tbl = v.as_table();
  const value *aliases_value = tbl != nullptr ? tbl->get("aliases") : nullptr;
  const orchard::dot::value_list *alias_items =
      aliases_value != nullptr ? aliases_value->as_list() : nullptr;
  if (alias_items != nullptr) {
    out.aliases_span = aliases_value->span();
    out.aliases.reserve(alias_items->size());
    for (const value &item : *alias_items) {
      if (const std::string *text = item.as_string())
        out.aliases.emplace_back(*text, item.span());
    }
  }
  if (out.aliases.size() != alias_names.size()) {
    out.aliases.clear();
    for (const std::string &name : alias_names)
      out.aliases.emplace_back(name, out.aliases_span);
  }

  return reader.finish(std::move(out));
}

inline convert_result<raw_help> from_value(tag<raw_help>, const value &v) {
  table_reader reader(v);
  raw_help out;
  reader.optional("layout", out.layout)
      .optional("max_width", out.max_width)
      .optional("indent", out.indent)
      .optional("column_gap", out.column_gap)
      .optional("show_defaults", out.show_defaults);
  return reader.finish(std::move(out));
}

inline convert_result<raw_cli> from_value(tag<raw_cli>, const value &v) {
  table_reader reader(v);
  raw_cli out;
  out.span = v.span();
  reader.optional("name", out.name)
      .optional("namespace", out.namespace_name)
      .optional("description", out.description)
      .optional("version", out.version)
      .optional("help", out.help)
      .optional("commands", out.commands);
  out.name_span = detail::field_span(v, "name");
  out.namespace_span = detail::field_span(v, "namespace");
  out.has_namespace = detail::has_field(v, "namespace");
  return reader.finish(std::move(out));
}

} // namespace petal_tooling::model

namespace {

using namespace orchard::dot;

using petal_tooling::model::raw_cli;
using petal_tooling::model::raw_command;
using petal_tooling::model::raw_option;
using petal_tooling::model::raw_positional;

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

// Tightened diagnostic span: prefer the offending value's own span when
// it carries a file, otherwise fall back to the enclosing span.
source_span tight_span(source_span value_span, source_span fallback) {
  return value_span.has_file() ? value_span : fallback;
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
      "alignas",       "alignof",     "and",
      "and_eq",        "asm",         "auto",
      "bitand",        "bitor",       "bool",
      "break",         "case",        "catch",
      "char",          "char8_t",     "char16_t",
      "char32_t",      "class",       "compl",
      "concept",       "const",       "consteval",
      "constexpr",     "constinit",   "const_cast",
      "continue",      "co_await",    "co_return",
      "co_yield",      "decltype",    "default",
      "delete",        "do",          "double",
      "dynamic_cast",  "else",        "enum",
      "explicit",      "export",      "extern",
      "false",         "float",       "for",
      "friend",        "goto",        "if",
      "inline",        "int",         "long",
      "mutable",       "namespace",   "new",
      "noexcept",      "not",         "not_eq",
      "nullptr",       "operator",    "or",
      "or_eq",         "private",     "protected",
      "public",        "register",    "reinterpret_cast",
      "requires",      "return",      "short",
      "signed",        "sizeof",      "static",
      "static_assert", "static_cast", "struct",
      "switch",        "template",    "this",
      "thread_local",  "throw",       "true",
      "try",           "typedef",     "typeid",
      "typename",      "union",       "unsigned",
      "using",         "virtual",     "void",
      "volatile",      "wchar_t",     "while",
      "xor",           "xor_eq",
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

command_spec parse_command_table(const raw_command &raw_command,
                                 diagnostics &errors,
                                 std::set<std::string> &command_names,
                                 std::set<std::string> &alias_names,
                                 std::set<std::string> &symbol_bases,
                                 std::set<std::string> &default_handlers,
                                 int depth) {
  command_spec command;
  command.name = raw_command.name;
  command.description = raw_command.description;
  command.usage = raw_command.usage;
  command.epilog = raw_command.epilog;
  command.aliases.reserve(raw_command.aliases.size());
  for (const auto &[alias_name, alias_span] : raw_command.aliases) {
    (void)alias_span;
    command.aliases.push_back(alias_name);
  }

  const source_span whole = raw_command.span;
  const source_span name_span = tight_span(raw_command.name_span, whole);

  if (depth > 8) {
    // The nesting cap is kept (see the design spec 6.6): the whole
    // subcommand table is the offending span at this depth.
    add_error(errors, whole,
              "subcommand nesting too deep in '" + command.name + "'");
    return command;
  }

  if (!valid_name(command.name)) {
    add_error(errors, name_span,
              "command name '" + command.name + "' is invalid");
  }
  if (command.name == "help" || command.name == "version") {
    add_error(errors, name_span,
              "command name '" + command.name + "' is reserved");
  }
  if (!command_names.insert(command.name).second) {
    add_error(errors, name_span, "duplicate command '" + command.name + "'");
  }
  for (const auto &[alias, alias_value_span] : raw_command.aliases) {
    const source_span span = tight_span(
        alias_value_span, tight_span(raw_command.aliases_span, whole));
    if (!valid_name(alias)) {
      add_error(errors, span, "alias '" + alias + "' is invalid");
    }
    if (alias == "help" || alias == "version") {
      add_error(errors, span, "alias '" + alias + "' is reserved");
    }
    if (alias == command.name) {
      add_error(errors, span, "alias '" + alias + "' duplicates its command");
    }
    if (!alias_names.insert(alias).second || command_names.count(alias) != 0) {
      add_error(errors, span, "duplicate alias '" + alias + "'");
    }
  }

  const std::string &explicit_handler = raw_command.handler;
  if (!explicit_handler.empty()) {
    command.handler = explicit_handler;
    command.explicit_handler = true;
    const source_span handler_span =
        tight_span(raw_command.handler_span, whole);
    if (!is_identifier(command.handler) || is_keyword(command.handler)) {
      add_error(errors, handler_span,
                "handler '" + command.handler +
                    "' is not a valid C++ identifier");
    } else if (command.handler == "config" || command.handler == "app" ||
               command.handler == "run") {
      add_error(errors, handler_span,
                "handler name '" + command.handler + "' is reserved");
    }
    default_handlers.insert(command.handler);
  }

  command.symbol = unique_name(
      sanitize_identifier(command.name.empty() ? "cmd" : command.name),
      symbol_bases);

  // Subcommands (recursive).
  {
    std::set<std::string> sub_names;
    std::set<std::string> sub_aliases;
    for (const petal_tooling::model::raw_command &sub_raw :
         raw_command.subcommands) {
      command_spec sub =
          parse_command_table(sub_raw, errors, sub_names, sub_aliases,
                              symbol_bases, default_handlers, depth + 1);
      command.subcommands.push_back(std::move(sub));
    }
  }

  if (!command.subcommands.empty() && command.explicit_handler == false) {
    // Branching node without explicit handler: no handler (nullptr).
    command.handler.clear();
  } else if (command.explicit_handler == false) {
    command.handler = unique_name("cmd_" + sanitize_identifier(command.name),
                                  default_handlers);
  }

  std::set<std::string> long_names;
  std::set<char> short_names;
  for (const raw_option &raw_opt : raw_command.options) {
    option_spec option;
    option.long_name = raw_opt.long_name;
    option.description = raw_opt.description;
    option.value_name = raw_opt.value_name;
    option.default_value = raw_opt.default_value;
    option.takes_value = raw_opt.takes_value;
    option.repeatable = raw_opt.repeatable;
    option.counted = raw_opt.counted;
    option.negatable = raw_opt.negatable;
    option.required = raw_opt.required;
    option.hidden = raw_opt.hidden;
    if (option.negatable && option.default_value.empty())
      option.default_value = "true";

    const source_span opt_whole = raw_opt.span;
    const source_span long_span = tight_span(raw_opt.long_span, opt_whole);
    const source_span short_span = tight_span(raw_opt.short_span, opt_whole);

    const std::string &short_name = raw_opt.short_text;
    if (short_name.size() == 1)
      option.short_name = short_name.front();
    else if (!short_name.empty())
      add_error(errors, short_span,
                "option short name must be exactly one character");
    if (!valid_name(option.long_name)) {
      add_error(errors, long_span,
                "option name '" + option.long_name + "' is invalid");
    }
    if (!long_names.insert(option.long_name).second) {
      add_error(errors, long_span,
                "duplicate option '--" + option.long_name + "' in command '" +
                    command.name + "'");
    }
    if (option.long_name == "help" || option.long_name == "version") {
      add_error(errors, long_span,
                "option name '--" + option.long_name + "' is reserved");
    }
    if (option.short_name != '\0') {
      if (!valid_short(option.short_name)) {
        add_error(errors, short_span,
                  "option short name is not a printable character");
      } else if (option.short_name == 'h' || option.short_name == 'V') {
        add_error(errors, short_span,
                  std::string{"option short name '-"} + option.short_name +
                      "' is reserved");
      } else if (!short_names.insert(option.short_name).second) {
        add_error(errors, short_span,
                  std::string{"duplicate short option '-"} + option.short_name +
                      "'");
      }
    }
    // Flag-combination errors point at the whole option table: no single
    // value is the offender.
    if (option.required && !option.takes_value) {
      add_error(errors, opt_whole,
                "required option '--" + option.long_name +
                    "' must take a value");
    }
    if (option.counted && option.takes_value) {
      add_error(errors, opt_whole,
                "counted option '--" + option.long_name +
                    "' cannot take a value");
    }
    if (option.negatable &&
        (option.takes_value || option.counted || option.repeatable)) {
      add_error(errors, opt_whole,
                "negatable option '--" + option.long_name +
                    "' cannot take a value, be counted, or repeat");
    }
    command.options.push_back(std::move(option));
  }

  std::set<std::string> positional_names;
  bool seen_optional = false;
  if (!command.subcommands.empty() && raw_command.has_positionals &&
      !raw_command.positionals.empty()) {
    add_error(errors, tight_span(raw_command.positionals_span, whole),
              "command '" + command.name +
                  "' cannot have both subcommands and positionals");
  }
  for (std::size_t index = 0; index < raw_command.positionals.size(); ++index) {
    const raw_positional &raw_pos = raw_command.positionals[index];
    positional_spec positional;
    positional.name = raw_pos.name;
    positional.description = raw_pos.description;
    positional.required = raw_pos.required;
    positional.variadic = raw_pos.variadic;
    const source_span pos_span = tight_span(raw_pos.name_span, raw_pos.span);
    if (!valid_name(positional.name)) {
      add_error(errors, pos_span,
                "positional name '" + positional.name + "' is invalid");
    }
    if (!positional_names.insert(positional.name).second) {
      add_error(errors, pos_span,
                "duplicate positional '" + positional.name + "' in command '" +
                    command.name + "'");
    }
    if (positional.variadic && index + 1 != raw_command.positionals.size()) {
      add_error(errors, pos_span,
                "variadic positional '" + positional.name + "' must be last");
    }
    if (!positional.required) {
      seen_optional = true;
    } else if (seen_optional) {
      add_error(errors, pos_span,
                "required positional '" + positional.name +
                    "' cannot follow an optional positional");
    }
    command.positionals.push_back(std::move(positional));
  }
  return command;
}

build_result build_spec(const raw_cli &raw,
                        std::string_view namespace_override) {
  build_result result;
  const source_span whole = raw.span;

  result.spec.name = raw.name;

  if (raw.help.has_value()) {
    result.spec.layout = raw.help->layout;
    result.spec.max_width = static_cast<std::size_t>(
        std::max<std::int64_t>(0, raw.help->max_width));
    result.spec.indent =
        static_cast<std::size_t>(std::max<std::int64_t>(0, raw.help->indent));
    result.spec.column_gap = static_cast<std::size_t>(
        std::max<std::int64_t>(0, raw.help->column_gap));
    result.spec.show_defaults = raw.help->show_defaults;
  }

  if (!namespace_override.empty()) {
    result.spec.namespace_name = std::string{namespace_override};
    if (!is_identifier(result.spec.namespace_name) ||
        is_keyword(result.spec.namespace_name)) {
      // An override has no source span of its own; tighten to the spec's
      // namespace value when one exists, else the whole document.
      const source_span span =
          raw.has_namespace ? tight_span(raw.namespace_span, whole) : whole;
      add_error(result.errors, span,
                "namespace '" + result.spec.namespace_name +
                    "' is not a valid C++ identifier");
    }
  } else if (!raw.namespace_name.empty()) {
    result.spec.namespace_name = raw.namespace_name;
    if (!is_identifier(result.spec.namespace_name) ||
        is_keyword(result.spec.namespace_name)) {
      add_error(result.errors, tight_span(raw.namespace_span, whole),
                "namespace '" + result.spec.namespace_name +
                    "' is not a valid C++ identifier");
    }
  } else {
    result.spec.namespace_name = sanitize_identifier(result.spec.name) + "_cli";
  }

  result.spec.version = raw.version;

  if (raw.commands.empty()) {
    add_error(result.errors, whole, "commands must be a list of tables");
    return result;
  }

  std::set<std::string> command_names;
  std::set<std::string> alias_names;
  std::set<std::string> symbol_bases;
  std::set<std::string> default_handlers;

  for (const raw_command &raw_cmd : raw.commands) {
    command_spec command =
        parse_command_table(raw_cmd, result.errors, command_names, alias_names,
                            symbol_bases, default_handlers, 0);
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

void collect_handlers(const command_spec &command, std::set<std::string> &seen,
                      std::vector<std::string> &ordered) {
  if (!command.handler.empty() && seen.insert(command.handler).second)
    ordered.push_back(command.handler);
  for (const auto &sub : command.subcommands)
    collect_handlers(sub, seen, ordered);
}

void emit_command_arrays(std::ostringstream &out, const command_spec &command) {
  for (const auto &sub : command.subcommands)
    emit_command_arrays(out, sub);
  if (!command.aliases.empty()) {
    out << "inline constexpr std::array<std::string_view, "
        << command.aliases.size() << "> " << command.symbol << "_aliases{{";
    for (std::size_t i = 0; i < command.aliases.size(); ++i) {
      if (i != 0)
        out << ", ";
      out << cpp_string(command.aliases[i]);
    }
    out << "}};\n\n";
  }
  if (!command.options.empty()) {
    out << "inline constexpr std::array<petal::option, "
        << command.options.size() << "> " << command.symbol << "_options{{\n";
    for (const option_spec &option : command.options)
      emit_option(out, option);
    out << "}};\n\n";
  }
  if (!command.positionals.empty()) {
    out << "inline constexpr std::array<petal::positional, "
        << command.positionals.size() << "> " << command.symbol
        << "_positionals{{\n";
    for (const positional_spec &positional : command.positionals)
      emit_positional(out, positional);
    out << "}};\n\n";
  }
  if (!command.subcommands.empty()) {
    out << "inline constexpr std::array<petal::command, "
        << command.subcommands.size() << "> " << command.symbol << "_subs{{\n";
    for (const auto &sub : command.subcommands) {
      out << "      {.name = " << cpp_string(sub.name);
      if (!sub.description.empty())
        out << ",\n       .description = " << cpp_string(sub.description);
      if (!sub.aliases.empty())
        out << ",\n       .aliases = " << sub.symbol << "_aliases";
      if (!sub.options.empty())
        out << ",\n       .options = " << sub.symbol << "_options";
      if (!sub.positionals.empty())
        out << ",\n       .positionals = " << sub.symbol << "_positionals";
      if (!sub.subcommands.empty())
        out << ",\n       .subcommands = " << sub.symbol << "_subs";
      if (!sub.usage.empty())
        out << ",\n       .usage = " << cpp_string(sub.usage);
      if (!sub.epilog.empty())
        out << ",\n       .epilog = " << cpp_string(sub.epilog);
      if (!sub.handler.empty())
        out << ",\n       .handler = &" << sub.handler;
      else
        out << ",\n       .handler = nullptr";
      out << "},\n";
    }
    out << "}};\n\n";
  }
}

std::string emit_header(const cli_spec &spec, std::string_view source_name) {
  std::ostringstream out;

  out << "// Generated by petal gen from " << source_name << ". Do not edit.\n"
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
    out << "  static constexpr std::string_view version = "
        << cpp_string(spec.version) << ";\n";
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
  out << "usage: " << prog
      << " <spec.cli.orchard> [-o <output.hpp>] "
         "[--namespace <name>] [--check | --preview]\n";
  return 2;
}

} // namespace

namespace petal_tooling {

int run_gen(std::string input, std::string output,
            std::string namespace_override, std::string_view prog,
            std::ostream &out, std::ostream &err) {
  return run_gen(std::move(input), std::move(output),
                 std::move(namespace_override), prog, out, err, gen_options{});
}

int run_gen(std::string input, std::string output,
            std::string namespace_override, std::string_view prog,
            std::ostream &out, std::ostream &err, gen_options options) {
  if (input.empty()) {
    err << prog << ": missing input spec\n";
    return usage(err, prog);
  }

  // Mode conflicts are usage errors (exit 2), decided before any I/O:
  // --check and --preview cannot combine, and neither combines with an
  // explicit output file (`-o <file>`; `-o -` is the same stdout target
  // as --preview, so it stays legal with --preview).
  const bool has_output_file = !output.empty() && output != "-";
  if (options.check && options.preview) {
    err << prog << ": --check and --preview are mutually exclusive\n";
    return usage(err, prog);
  }
  if (options.preview && has_output_file) {
    err << prog << ": --preview is mutually exclusive with -o <file>\n";
    return usage(err, prog);
  }
  if (options.check && has_output_file) {
    err << prog << ": --check is mutually exclusive with -o <file>\n";
    return usage(err, prog);
  }

  // `map` owns every source text the spans in |loaded| and |built| point
  // into; it stays alive in this scope across all diagnostic rendering.
  source_map map;

  // `@cli` selects petal's embedded CLI schema through dotorchard's
  // custom-directive hook. Any other tag is declined, which fails the
  // load with `unresolved_directive`.
  const custom_directive_resolver resolve_cli = [&map](std::string_view tag,
                                                       const file_path &)
      -> std::expected<std::optional<schema>, diagnostics> {
    if (tag != "cli")
      return std::nullopt;
    auto parsed =
        parse_schema(map, "<petal-cli-schema>", std::string{cli_schema});
    if (!parsed)
      return std::unexpected(std::move(parsed.error()));
    return std::optional<schema>{std::move(*parsed)};
  };

  auto loaded = load_model_all<petal_tooling::model::raw_cli>(
      map, file_path{input}, resolve_cli);
  if (!loaded) {
    write_diagnostics(err, loaded.error(), map);
    return 1;
  }

  // `load()` also accepts `@schema` (another file), `@no-schema` (no
  // validation at all), and the sibling convention. None of those
  // validate against the CLI schema, so require `@cli` explicitly rather
  // than generating from an unchecked or wrongly-checked document.
  if (loaded->directive.kind != schema_directive_kind::custom ||
      loaded->directive.tag != "cli") {
    write_diagnostics(err, loaded->warnings, map);
    const diagnostics missing{make_error(
        diag_code::missing_schema, loaded->model.span,
        "'" + input + "' must start with '@cli' to select the CLI schema")};
    write_diagnostics(err, missing, map);
    return 1;
  }

  // Non-fatal load warnings are surfaced, never dropped.
  write_diagnostics(err, loaded->warnings, map);

  build_result built = build_spec(loaded->model, namespace_override);
  if (!built.errors.empty()) {
    write_diagnostics(err, built.errors, map);
    return 1;
  }

  if (options.check)
    return 0;

  const std::string source_name =
      std::filesystem::path{input}.filename().string();
  const std::string header = emit_header(built.spec, source_name);

  if (options.preview || output == "-") {
    out << header;
    return 0;
  }

  if (output.empty()) {
    std::filesystem::path path{input};
    path.replace_extension(".hpp");
    output = path.string();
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
