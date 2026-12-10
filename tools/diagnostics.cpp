// SPDX-License-Identifier: MIT

// Petal-rendered diagnostics: each orchard diagnostic becomes a petal
// `box` (heavy borders for errors, single-line otherwise) titled with its
// severity and code, containing a `table` of location/code/message, a
// `rule`, and a verbatim source snippet with a caret underline. The
// snippet is a small custom renderable because petal's `text` node wraps
// and collapses whitespace, which would destroy source indentation and
// caret alignment; the surrounding structure still uses stock nodes.

#include "diagnostics.hpp"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <ostream>
#include <petal/render.hpp>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace petal_tooling {
namespace {

namespace render = petal::render;
using orchard::dot::diagnostic;
using orchard::dot::line_col;
using orchard::dot::source_map;
using orchard::dot::source_span;

constexpr std::size_t diagnostic_width = 80;

constexpr render::theme error_theme{
    .border = petal::style{.fg = petal::color::red},
    .heading =
        petal::style{.fg = petal::color::red, .tm = petal::text_modifier::bold},
    .option = petal::style{},
    .description = petal::style{},
    .muted = petal::style{.fg = petal::color::bright_black},
};

constexpr render::theme warning_theme{
    .border = petal::style{.fg = petal::color::yellow},
    .heading = petal::style{.fg = petal::color::yellow,
                            .tm = petal::text_modifier::bold},
    .option = petal::style{},
    .description = petal::style{},
    .muted = petal::style{.fg = petal::color::bright_black},
};

constexpr render::theme note_theme{
    .border = petal::style{.fg = petal::color::cyan},
    .heading = petal::style{.fg = petal::color::cyan,
                            .tm = petal::text_modifier::bold},
    .option = petal::style{},
    .description = petal::style{},
    .muted = petal::style{.fg = petal::color::bright_black},
};

const render::theme &theme_for(const diagnostic &diag) noexcept {
  switch (diag.level) {
  case orchard::dot::severity::warning:
    return warning_theme;
  case orchard::dot::severity::note:
    return note_theme;
  case orchard::dot::severity::error:
  default:
    return error_theme;
  }
}

std::string_view severity_name(orchard::dot::severity level) noexcept {
  switch (level) {
  case orchard::dot::severity::warning:
    return "warning";
  case orchard::dot::severity::note:
    return "note";
  case orchard::dot::severity::error:
  default:
    return "error";
  }
}

struct located_span {
  bool has_location{false};
  std::string location;        // "file:line:column"
  std::string line_text;       // verbatim source line (no terminator)
  std::size_t caret_column{};  // display columns before the span
  std::size_t caret_length{1}; // display columns covered on this line
};

located_span locate_span(const source_span &span, const source_map &map) {
  located_span out;
  if (!span.has_file() || span.file >= map.size())
    return out;

  const orchard::dot::source_file &file = map.get(span.file);
  const std::size_t begin = std::min<std::size_t>(span.begin, file.size());
  const line_col pos = file.locate(static_cast<std::uint32_t>(begin));
  const std::string_view line = file.line_text(pos.line);

  std::size_t prefix_bytes =
      pos.column > 0 ? static_cast<std::size_t>(pos.column - 1) : 0;
  prefix_bytes = std::min(prefix_bytes, line.size());

  std::size_t span_bytes = 0;
  if (span.end > begin && prefix_bytes < line.size()) {
    const std::size_t available = line.size() - prefix_bytes;
    const std::size_t wanted = static_cast<std::size_t>(span.end) - begin;
    span_bytes = std::min(wanted, available);
  }

  out.has_location = true;
  out.location = std::string{file.name()} + ":" + std::to_string(pos.line) +
                 ":" + std::to_string(pos.column);
  out.line_text = std::string{line};
  out.caret_column = render::display_width(line.substr(0, prefix_bytes));
  const std::size_t width =
      render::display_width(line.substr(prefix_bytes, span_bytes));
  out.caret_length = width == 0 ? 1 : width;
  return out;
}

// Verbatim source line plus caret underline. Unlike `text`, this node
// never wraps or collapses whitespace; it only truncates (on a display
// column boundary) lines wider than the context.
class snippet_node {
public:
  explicit snippet_node(located_span located) : _located(std::move(located)) {}

  render::size measure(const render::context &ctx) const {
    const std::size_t line_width = render::display_width(_located.line_text);
    const std::size_t caret_end = _located.caret_column + _located.caret_length;
    return {std::min(ctx.width, std::max(line_width, caret_end)), 2};
  }

  void render(const render::context &ctx, std::ostream &out) const {
    const std::size_t width = ctx.width == 0 ? diagnostic_width : ctx.width;
    const std::string_view line{_located.line_text};
    const std::size_t bytes = render::detail::bytes_for_width(line, width);
    out << line.substr(0, bytes) << '\n';

    const std::size_t column = std::min(_located.caret_column, width);
    std::size_t length = _located.caret_length;
    if (column + length > width)
      length = width > column ? width - column : 1;
    if (length == 0)
      length = 1;
    out << std::string(column, ' ') << std::string(length, '^') << '\n';
  }

private:
  located_span _located;
};

// Body of one diagnostic box: location/code/message table, a labeled
// rule, the snippet (or a placeholder), and one text line per note.
class diagnostic_body_node {
public:
  diagnostic_body_node(const diagnostic &diag, const source_map &map)
      : _code{orchard::dot::code_name(diag.code)}, _message{diag.message},
        _located{locate_span(diag.span, map)} {
    for (const orchard::dot::diagnostic_note &note : diag.notes) {
      std::string text = "note: " + note.message;
      const located_span note_located = locate_span(note.span, map);
      if (note_located.has_location)
        text += " (" + note_located.location + ")";
      _notes.push_back(std::move(text));
    }
  }

  render::size measure(const render::context &ctx) const {
    // A box sizes itself from the widest child line; claiming the full
    // context width keeps the diagnostic box full-width (up to the
    // caller's render width). Height is only an estimate: the box
    // renders its buffer line by line regardless.
    return {ctx.width, 5 + _notes.size()};
  }

  void render(const render::context &ctx, std::ostream &out) const {
    const std::vector<render::column_options> columns{
        render::column_options{.align = render::alignment::left, .width = 9},
        render::column_options{.align = render::alignment::left, .width = 0},
    };
    const render::table_node table(
        {{"location", _located.has_location
                          ? _located.location
                          : std::string{"(no source location)"}},
         {"code", _code},
         {"message", _message}},
        columns, render::table_options{.header = false, .borders = false});
    table.render(ctx, out);

    const render::rule_node rule(render::rule_options{
        .label = "source", .label_align = render::alignment::left});
    rule.render(ctx, out);

    if (_located.has_location) {
      snippet_node{_located}.render(ctx, out);
    } else {
      render::text_node{std::string{"(no source snippet)"}}.render(ctx, out);
    }

    for (const std::string &note : _notes)
      render::text_node{note}.render(ctx, out);
  }

private:
  std::string _code;
  std::string _message;
  located_span _located;
  std::vector<std::string> _notes;
};

auto diagnostic_box(const diagnostic &diag, const source_map &map) {
  render::box_options opts;
  opts.title = std::string{severity_name(diag.level)} + " [" +
               std::string{orchard::dot::code_name(diag.code)} + "]";
  opts.borders = diag.level == orchard::dot::severity::error
                     ? render::border_style::heavy
                     : render::border_style::single;
  opts.pad = render::padding{.left = 1, .right = 1, .top = 0, .bottom = 0};
  return render::box(diagnostic_body_node{diag, map}, std::move(opts));
}

} // namespace

void write_diagnostics(std::ostream &err, std::span<const diagnostic> diags,
                       const source_map &map) {
  bool first = true;
  for (const diagnostic &diag : diags) {
    if (!first)
      err << '\n';
    first = false;
    render::draw(diagnostic_box(diag, map), err,
                 render::render_options{.width = diagnostic_width,
                                        .palette = &theme_for(diag),
                                        .profile = std::nullopt});
  }
}

std::string render_diagnostics_to_string(std::span<const diagnostic> diags,
                                         const source_map &map) {
  std::string out;
  bool first = true;
  for (const diagnostic &diag : diags) {
    if (!first)
      out += '\n';
    first = false;
    out += render::render_to_string(
        diagnostic_box(diag, map),
        render::render_options{.width = diagnostic_width,
                               .palette = &theme_for(diag),
                               .profile = petal::color_profile::none});
  }
  return out;
}

} // namespace petal_tooling
