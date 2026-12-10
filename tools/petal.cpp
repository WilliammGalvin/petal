// SPDX-License-Identifier: MIT

// The `petal` developer CLI, built on petal itself:
//
//   petal gen <spec.cli.orchard> [-o <output.hpp>] [--namespace <name>]
//                              [--check | --preview]
//   petal help [gen] / petal version / petal gen --help
//
// `gen` is currently the only subcommand; the legacy `petal-gen`
// executable (tools/petal_gen.cpp) wraps the same core.

#include <array>
#include <iostream>
#include <string>
#include <string_view>

#include <petal/petal.hpp>

#include "gen_action.hpp"

#ifndef PETAL_VERSION
#define PETAL_VERSION "dev"
#endif

namespace {

using namespace petal;

int cmd_gen(const command_context &ctx) {
  const std::span<const std::string_view> specs = ctx.positionals();
  std::string input{specs.empty() ? std::string_view{} : specs.front()};
  const std::string output{ctx.value("output").value_or("")};
  const std::string ns{ctx.value("namespace").value_or("")};
  const petal_tooling::gen_options options{.check = ctx.flag("check"),
                                           .preview = ctx.flag("preview")};
  return petal_tooling::run_gen(std::move(input), std::move(output),
                                std::move(ns), "petal gen", std::cout,
                                std::cerr, options);
}

static constexpr std::array<option, 4> gen_options{{
    {.long_name = "output",
     .short_name = 'o',
     .description = "Output header path ('-' for stdout; default: <spec> "
                    "with a .hpp extension)",
     .value_name = "OUTPUT",
     .flags = option_flag::takes_value},
    {.long_name = "namespace",
     .description = "Override the generated C++ namespace",
     .value_name = "NAME",
     .flags = option_flag::takes_value},
    {.long_name = "check",
     .description = "Validate the spec only; write no output",
     .flags = option_flag::none},
    {.long_name = "preview",
     .description = "Print the generated header to stdout (mutually "
                    "exclusive with -o <file>)",
     .flags = option_flag::none},
}};

static constexpr std::array<positional, 1> gen_positionals{{
    {.name = "spec",
     .description = "Input .cli.orchard spec (must start with @cli)",
     .required = true},
}};

static constexpr std::array<command, 1> petal_commands{{
    {.name = "gen",
     .description = "Generate a C++ CLI header from an .orchard spec",
     .options = gen_options,
     .positionals = gen_positionals,
     .handler = &cmd_gen},
}};

struct petal_cli {
  static constexpr std::string_view name = "petal";
  static constexpr std::string_view version = PETAL_VERSION;
  static constexpr help_style help{.layout = help_layout::auto_};
  static constexpr std::array<command, 1> commands = petal_commands;
};

using app = cli<petal_cli>;

static_assert(app::command_count() == 1);
#if defined(__SANITIZE_ADDRESS__)
// ASan-instrumented statics are not constant-expression addresses, so the
// pointer-comparing find() asserts below cannot be consteval'd. The name
// check covers the same ground (find() itself is exercised by the tests).
static_assert(app::commands()[0].name == "gen");
#else
static_assert(app::find("gen") != nullptr);
static_assert(app::find("nope") == nullptr);
#endif
static_assert(app::version() == PETAL_VERSION);

} // namespace

int main(int argc, char **argv) {
  return app::run(argc, argv);
}
