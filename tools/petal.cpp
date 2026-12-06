// SPDX-License-Identifier: MIT

// The `petal` developer CLI, built on petal itself:
//
//   petal gen <spec.cli.orchard> [-o <output.hpp>] [--namespace <name>]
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
  return petal_tooling::run_gen(std::move(input), std::move(output),
                                std::move(ns), "petal gen", std::cout,
                                std::cerr);
}

static constexpr std::array<option, 2> gen_options{{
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
static_assert(app::find("gen") != nullptr);
static_assert(app::find("nope") == nullptr);
static_assert(app::version() == PETAL_VERSION);

} // namespace

int main(int argc, char **argv) { return app::run(argc, argv); }
