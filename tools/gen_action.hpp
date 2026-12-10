// SPDX-License-Identifier: MIT
#pragma once

// Shared implementation behind the `petal gen` subcommand and the legacy
// `petal-gen` executable. Argument parsing lives with each entry point;
// everything from spec load to header emission lives here.

#include <iosfwd>
#include <string>
#include <string_view>

namespace petal_tooling {

// Mode flags for `run_gen`. Default (both false) writes the generated
// header to the output path (or stdout for "-"). `check` validates only
// and writes nothing; `preview` prints the header to `out` instead of a
// file. The two are mutually exclusive, and each is mutually exclusive
// with an explicit `-o <file>` output (a usage error, exit code 2).
struct gen_options {
  bool check{false};
  bool preview{false};
};

// Runs the generator pipeline: load + validate `<spec>` (must start with
// `@cli`), build the CLI model, emit the header. `output` defaults to
// `<spec>` with a `.hpp` extension; `-` writes to `out`. `prog` prefixes
// diagnostics (e.g. "petal gen" or "petal-gen"). Returns a process exit
// code (0 on success, 1 on I/O/validation failure, 2 on usage error).
int run_gen(std::string input, std::string output,
            std::string namespace_override, std::string_view prog,
            std::ostream &out, std::ostream &err);
int run_gen(std::string input, std::string output,
            std::string namespace_override, std::string_view prog,
            std::ostream &out, std::ostream &err, gen_options options);

} // namespace petal_tooling
