// SPDX-License-Identifier: MIT

// Legacy entry point. `petal gen` (tools/petal.cpp) is the canonical CLI;
// this wrapper preserves the historical `petal-gen <spec> ...` invocation
// for existing scripts and build rules.

#include <iostream>
#include <string>
#include <string_view>

#include "gen_action.hpp"

namespace {

int legacy_usage(std::ostream &out) {
  out << "usage: petal-gen <spec.cli.orchard> [-o <output.hpp>] "
         "[--namespace <name>]\n"
      << "  (legacy wrapper; prefer `petal gen <spec.cli.orchard> ...`)\n";
  return 2;
}

} // namespace

int main(int argc, char **argv) {
  std::string input;
  std::string output;
  std::string namespace_override;

  for (int i = 1; i < argc; ++i) {
    const std::string_view arg{argv[i]};

    if (arg == "-h" || arg == "--help") {
      return legacy_usage(std::cout);
    }

    if (arg == "-o" || arg == "--output") {
      if (++i >= argc) {
        std::cerr << "petal-gen: missing output path\n";
        return legacy_usage(std::cerr);
      }
      output = argv[i];
      continue;
    }

    if (arg == "--namespace") {
      if (++i >= argc) {
        std::cerr << "petal-gen: missing namespace\n";
        return legacy_usage(std::cerr);
      }
      namespace_override = argv[i];
      continue;
    }

    if (!arg.empty() && arg.front() == '-') {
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
                                std::cout, std::cerr);
}
