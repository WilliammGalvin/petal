// SPDX-License-Identifier: MIT
#pragma once

// Petal-rendered diagnostics for the codegen tools.
//
// Orchard diagnostics carry source spans into a `source_map`; this header
// renders them with petal's render nodes (box/rule/table + theme) instead
// of orchard's plain-text `render_all` format. The `map` argument must
// outlive the call exactly as it must outlive the diagnostics themselves
// (in `run_gen` the map lives in function scope across every render).

#include <iosfwd>
#include <orchard/dot/base/diagnostic.hpp>
#include <orchard/dot/base/source_file.hpp>
#include <span>
#include <string>

namespace petal_tooling {

// Renders `diags` (errors, warnings, and notes alike) as boxed petal
// diagnostics on `err`. The color profile is auto-detected from `err`, so
// piped output stays free of escape codes. An empty list writes nothing.
void write_diagnostics(std::ostream &err,
                       std::span<const orchard::dot::diagnostic> diags,
                       const orchard::dot::source_map &map);

// String form of the same rendering, pinned to the `none` color profile
// (deterministic snapshots: no escape codes, fixed 80-column width).
[[nodiscard]] std::string
render_diagnostics_to_string(std::span<const orchard::dot::diagnostic> diags,
                             const orchard::dot::source_map &map);

} // namespace petal_tooling
