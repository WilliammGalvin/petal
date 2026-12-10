// SPDX-License-Identifier: MIT

// Legacy entry point. `petal gen` (tools/petal.cpp) is the canonical CLI;
// this wrapper preserves the historical `petal-gen <spec> ...` invocation
// for existing scripts and build rules. It shares the `run_gen` core and
// mirrors the canonical spellings: `--output=<file>` / `--namespace=<name>`
// attached forms, `-o<file>` short-attached form, `--check`, `--preview`,
// `--help` (exit 0), and `version` / `--version` / `-V` printing
// "petal-gen <version>" like `petal version` prints "petal <version>".

#include <iostream>
#include <string>
#include <string_view>
#include <utility>

#include "gen_action.hpp"

#ifndef PETAL_VERSION
#define PETAL_VERSION "dev"
#endif

namespace {

int legacy_usage(std::ostream &out) {
  out << "usage: petal-gen <spec.cli.orchard> [-o <output.hpp>] "
         "[--namespace <name>] [--check | --preview]\n"
      << "  (legacy wrapper; prefer `petal gen <spec.cli.orchard> ...`)\n";
  return 2;
}

// Splits "--name=value" / "-o=value" into the name and the attached value.
// Returns false when `arg` carries no '='.
bool split_attached(std::string_view arg, std::string_view &name,
                    std::string_view &value) {
  const std::size_t eq = arg.find('=');
  if (eq == std::string_view::npos)
    return false;
  name = arg.substr(0, eq);
  value = arg.substr(eq + 1);
  return true;
}

} // namespace

int main(int argc, char **argv) {
  std::string input;
  std::string output;
  std::string namespace_override;
  petal_tooling::gen_options options;
  bool positional_only = false;

  for (int i = 1; i < argc; ++i) {
    const std::string_view arg{argv[i]};

    if (!positional_only && arg == "--") {
      positional_only = true;
      continue;
    }

    if (!positional_only && (arg == "-h" || arg == "--help")) {
      legacy_usage(std::cout);
      return 0;
    }

    if (!positional_only && i == 1 &&
        (arg == "version" || arg == "--version" || arg == "-V")) {
      std::cout << "petal-gen " << PETAL_VERSION << '\n';
      return 0;
    }

    if (!positional_only && (arg == "--check" || arg == "--preview")) {
      if (arg == "--check")
        options.check = true;
      else
        options.preview = true;
      continue;
    }

    // Attached forms: --output=<file>, --namespace=<name>, -o=<file>.
    std::string_view attached_name;
    std::string_view attached_value;
    if (!positional_only &&
        split_attached(arg, attached_name, attached_value) &&
        (attached_name == "--output" || attached_name == "--namespace" ||
         attached_name == "-o")) {
      if (attached_name == "--namespace")
        namespace_override = attached_value;
      else
        output = attached_value;
      continue;
    }

    // Short-attached form: -o<file>.
    if (!positional_only && arg.size() > 2 && arg.substr(0, 2) == "-o") {
      output = arg.substr(2);
      continue;
    }

    if (!positional_only && (arg == "-o" || arg == "--output")) {
      if (++i >= argc) {
        std::cerr << "petal-gen: missing output path\n";
        return legacy_usage(std::cerr);
      }
      output = argv[i];
      continue;
    }

    if (!positional_only && arg == "--namespace") {
      if (++i >= argc) {
        std::cerr << "petal-gen: missing namespace\n";
        return legacy_usage(std::cerr);
      }
      namespace_override = argv[i];
      continue;
    }

    if (!positional_only && !arg.empty() && arg.front() == '-') {
      std::cerr << "petal-gen: unknown option '" << arg << "'\n";
      return legacy_usage(std::cerr);
    }

    if (!input.empty()) {
      std::cerr << "petal-gen: unexpected argument '" << arg << "'\n";
      return legacy_usage(std::cerr);
    }

    input = arg;
  }

  return petal_tooling::run_gen(std::move(input), std::move(output),
                                std::move(namespace_override), "petal-gen",
                                std::cout, std::cerr, options);
}
