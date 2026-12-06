// SPDX-License-Identifier: MIT
#pragma once

// Shared implementation behind the `petal gen` subcommand and the legacy
// `petal-gen` executable. Argument parsing lives with each entry point;
// everything from spec load to header emission lives here.

#include <iosfwd>
#include <string>
#include <string_view>

namespace petal_tooling {

// Runs the generator pipeline: load + validate `<spec>` (must start with
// `@cli`), build the CLI model, emit the header. `output` defaults to
// `<spec>` with a `.hpp` extension; `-` writes to `out`. `prog` prefixes
// diagnostics (e.g. "petal gen" or "petal-gen"). Returns a process exit
// code (0 on success, 1 on I/O/validation failure, 2 on usage error).
int run_gen(std::string input, std::string output,
            std::string namespace_override, std::string_view prog,
            std::ostream &out, std::ostream &err);

} // namespace petal_tooling
