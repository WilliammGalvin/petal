// SPDX-License-Identifier: MIT
#pragma once

// Compile-time vs runtime in help rendering.
//
// Compile-time: `help_style` (layout, max_width, indent, column_gap,
// show_defaults) lives in the CLI config and is selected with
// `static constexpr help_style help{...}`; `command::usage` and
// `command::epilog` override generated text per command. Invalid specs are
// rejected at compile time (see <petal/petal.hpp>).
// Runtime: rendering itself (ostream output, wrapping, column choice) runs at
// runtime. Width resolves as max_width -> detected width (the platform seam:
// COLUMNS -> terminal ioctl -> 80); pass an explicit width to
// render_help/render_command_help for deterministic tests. Allowed runtime
// inputs are COLUMNS, NO_COLOR/TTY detection, and argv.
//
// Help is rendered on top of the render core: wrapping and visible-width
// measurement reuse `petal::render` primitives (`display_width`, `wrap_text`)
// so help, tables, and boxes agree on CJK/emoji widths.

#include <algorithm>
#include <cstddef>
#include <ostream>
#include <petal/input/command_spec.hpp>
#include <petal/render/core.hpp>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace petal {
namespace detail {

// Shares the render core's single detected_width() (platform seam), so
// help, tables, and boxes agree on the resolved terminal width.
inline std::size_t resolve_width(const help_style &style,
                                 std::size_t width) noexcept {
  if (width != 0)
    return width;

  if (style.max_width != 0)
    return style.max_width;

  return render::detail::detected_width();
}

// Wrapping delegates to the render core so help and render nodes share the
// same Unicode width rules (wide CJK/emoji count 2, combining marks count 0).
inline std::vector<std::string> wrap_words(std::string_view text,
                                           std::size_t width) {
  if (width == 0)
    width = 1;
  return render::detail::wrap_text(text, width);
}

struct help_entry {
  std::string left;
  std::string description;
};

inline std::string option_synopsis(const option &opt) {
  std::string out;

  if (opt.short_name != '\0') {
    out += '-';
    out += opt.short_name;
    out += ", ";
  } else {
    out += "    ";
  }

  out += "--";
  if (has_flag(opt.flags, option_flag::negatable))
    out += "[no-]";

  out += opt.long_name;

  if (has_flag(opt.flags, option_flag::takes_value)) {
    out += " <";
    out += opt.value_name.empty() ? std::string_view{"VALUE"} : opt.value_name;
    out += '>';
  }

  return out;
}

inline std::string option_description(const option &opt,
                                      const help_style &style) {
  std::string out{opt.description};
  if (style.show_defaults && !opt.default_value.empty()) {
    if (!out.empty())
      out += ' ';
    out += "[default: ";
    out.append(opt.default_value);
    out += ']';
  }

  return out;
}

inline std::vector<help_entry> option_entries(std::span<const option> options,
                                              const help_style &style) {
  std::vector<help_entry> entries;
  for (const option &opt : options) {
    if (has_flag(opt.flags, option_flag::hidden))
      continue;

    entries.push_back({option_synopsis(opt), option_description(opt, style)});
  }

  return entries;
}

inline std::string command_display_name(const command &cmd) {
  std::string out{cmd.name};
  for (const std::string_view alias : cmd.aliases) {
    out += ", ";
    out.append(alias);
  }
  return out;
}

// Applies theme roles to help text. An unset palette (the default)
// paints nothing, keeping help byte-identical to the unthemed output;
// width math elsewhere always uses the plain text, so painted spans
// never disturb layout. Roles: heading for "Usage:"/section titles,
// option for left-column names, description for description text, and
// muted for secondary text (version line, alias list, epilog).
struct help_painter {
  const render::theme *palette{nullptr};
  color_profile profile{color_profile::none};
  bool decorations{false};

  std::string apply(std::string_view text, const style &st) const {
    if (palette == nullptr || text.empty() ||
        !petal::detail::style_emits(st, profile, decorations))
      return std::string{text};
    std::ostringstream out;
    petal::detail::write_style(out, st, profile, decorations);
    out << text << ansi::reset;
    return out.str();
  }

  std::string heading(std::string_view text) const {
    return palette != nullptr ? apply(text, palette->heading)
                              : std::string{text};
  }

  std::string option(std::string_view text) const {
    return palette != nullptr ? apply(text, palette->option)
                              : std::string{text};
  }

  std::string description(std::string_view text) const {
    return palette != nullptr ? apply(text, palette->description)
                              : std::string{text};
  }

  std::string muted(std::string_view text) const {
    return palette != nullptr ? apply(text, palette->muted) : std::string{text};
  }
};

inline help_painter painter_for(const help_style &style,
                                const std::ostream &os) {
  if (style.palette == nullptr)
    return {};
  if (style.profile.has_value())
    return help_painter{style.palette, *style.profile, true};
  const color_detection detection = detect_color_for_stream(os);
  return help_painter{style.palette, detection.profile, detection.decorations};
}

inline void render_vertical(std::ostream &os,
                            const std::vector<help_entry> &entries,
                            const help_style &style, std::size_t width,
                            const help_painter &painter = {}) {
  const std::size_t gap = style.column_gap == 0 ? 2 : style.column_gap;
  std::size_t left_width = 0;
  for (const help_entry &entry : entries)
    left_width = std::max(left_width, render::display_width(entry.left));

  for (const help_entry &entry : entries) {
    os << std::string(style.indent, ' ') << painter.option(entry.left);

    if (entry.description.empty()) {
      os << '\n';
      continue;
    }

    const std::size_t entry_width = render::display_width(entry.left);
    const std::size_t prefix = style.indent + left_width + gap;
    if (prefix >= width) {
      os << '\n';
      const std::size_t desc_width =
          width > style.indent + 2 ? width - style.indent - 2 : 1;
      for (const std::string &line :
           render::detail::wrap_text(entry.description, desc_width))
        os << std::string(style.indent + 2, ' ') << painter.description(line)
           << '\n';

      continue;
    }

    os << std::string(left_width - entry_width, ' ') << std::string(gap, ' ');

    const std::vector<std::string> lines =
        render::detail::wrap_text(entry.description, width - prefix);
    os << painter.description(lines.front()) << '\n';
    for (std::size_t i = 1; i < lines.size(); ++i)
      os << std::string(prefix, ' ') << painter.description(lines[i]) << '\n';
  }
}

inline void render_horizontal(std::ostream &os,
                              const std::vector<help_entry> &entries,
                              const help_style &style, std::size_t width,
                              const help_painter &painter = {}) {
  if (entries.empty())
    return;

  const std::size_t gap = style.column_gap == 0 ? 2 : style.column_gap;
  std::size_t left_width = 0;
  for (const help_entry &entry : entries)
    left_width = std::max(left_width, render::display_width(entry.left));

  const std::size_t content_width =
      width > style.indent ? width - style.indent : width;
  const std::size_t min_desc = 24;
  const std::size_t min_cell = left_width + gap + min_desc;

  std::size_t columns = (content_width + gap) / (min_cell + gap);
  columns = std::max<std::size_t>(columns, 1);
  columns = std::min(columns, entries.size());

  if (columns == 1) {
    render_vertical(os, entries, style, width, painter);
    return;
  }

  const std::size_t cell_width =
      (content_width - (columns - 1) * gap) / columns;
  if (cell_width <= left_width + gap) {
    render_vertical(os, entries, style, width, painter);
    return;
  }

  const std::size_t desc_width = cell_width - left_width - gap;

  for (std::size_t row = 0; row < entries.size(); row += columns) {
    std::vector<std::vector<std::string>> cells;
    std::size_t height = 1;

    for (std::size_t column = 0; column < columns; ++column) {
      const std::size_t index = row + column;
      if (index >= entries.size()) {
        cells.emplace_back();
        continue;
      }

      const help_entry &entry = entries[index];
      std::vector<std::string> lines;

      if (entry.description.empty()) {
        lines.push_back(painter.option(entry.left));
      } else {
        const std::vector<std::string> wrapped =
            render::detail::wrap_text(entry.description, desc_width);
        const std::size_t entry_width = render::display_width(entry.left);
        lines.push_back(painter.option(entry.left) +
                        std::string(left_width - entry_width + gap, ' ') +
                        painter.description(wrapped.front()));
        for (std::size_t i = 1; i < wrapped.size(); ++i)
          lines.push_back(std::string(left_width + gap, ' ') +
                          painter.description(wrapped[i]));
      }

      height = std::max(height, lines.size());
      cells.push_back(std::move(lines));
    }

    for (std::size_t line = 0; line < height; ++line) {
      os << std::string(style.indent, ' ');
      for (std::size_t column = 0; column < columns; ++column) {
        const std::string text =
            line < cells[column].size() ? cells[column][line] : std::string{};
        os << text;

        if (column + 1 < columns) {
          const std::size_t text_width = render::display_width(text);
          const std::size_t padding =
              cell_width > text_width ? cell_width - text_width : 0;
          os << std::string(padding, ' ') << std::string(gap, ' ');
        }
      }
      os << '\n';
    }
  }
}

inline std::string usage_suffix(std::string_view program, const command &cmd) {
  if (!cmd.usage.empty())
    return std::string{cmd.usage};

  std::string out{program};
  out += ' ';
  out += cmd.name;

  if (!cmd.subcommands.empty()) {
    out += " <subcommand> [args...]";
    return out;
  }

  if (!cmd.options.empty())
    out += " [options]";

  if (cmd.positionals.empty()) {
    out += " [args...]";
    return out;
  }

  for (const positional &spec : cmd.positionals) {
    out += ' ';
    out += spec.required ? '<' : '[';
    out += spec.name;
    out += spec.required ? '>' : ']';
    if (spec.variadic)
      out += "...";
  }

  return out;
}

inline void render_general_help(std::ostream &os, std::string_view program,
                                std::span<const command> commands,
                                const help_style &style, std::size_t width,
                                std::string_view version = {},
                                const help_painter &painter = {}) {
  width = resolve_width(style, width);

  if (!version.empty()) {
    std::string title{program};
    title += ' ';
    title.append(version);
    os << painter.muted(title) << '\n';
  }
  os << painter.heading("Usage:") << ' ' << program
     << " <command> [args...]\n\n";
  os << painter.heading("Commands:") << '\n';

  std::size_t name_width = render::display_width("help");
  if (!version.empty())
    name_width = std::max(name_width, render::display_width("version"));
  for (const command &cmd : commands)
    name_width =
        std::max(name_width, render::display_width(command_display_name(cmd)));

  const std::size_t gap = style.column_gap == 0 ? 2 : style.column_gap;
  const std::size_t prefix = style.indent + name_width + gap;

  const auto row = [&](std::string_view name, std::string_view description) {
    os << std::string(style.indent, ' ') << painter.option(name);
    if (description.empty()) {
      os << '\n';
      return;
    }

    const std::size_t name_w = render::display_width(name);
    os << std::string(name_width - name_w + gap, ' ');
    const std::size_t desc_width = width > prefix ? width - prefix : 1;
    const std::vector<std::string> lines =
        render::detail::wrap_text(description, desc_width);
    os << painter.description(lines.front()) << '\n';
    for (std::size_t i = 1; i < lines.size(); ++i)
      os << std::string(prefix, ' ') << painter.description(lines[i]) << '\n';
  };

  for (const command &cmd : commands)
    row(command_display_name(cmd), cmd.description);

  row("help", "Show this help message");
  if (!version.empty())
    row("version", "Show version information");
}

inline void render_command(std::ostream &os, std::string_view program,
                           const command &cmd, const help_style &style,
                           std::size_t width,
                           const help_painter &painter = {}) {
  width = resolve_width(style, width);

  os << painter.heading("Usage:") << ' ' << usage_suffix(program, cmd)
     << "\n\n";

  if (!cmd.description.empty()) {
    for (const std::string &line :
         render::detail::wrap_text(cmd.description, width))
      os << painter.description(line) << '\n';
    os << '\n';
  }

  if (!cmd.aliases.empty()) {
    os << painter.heading("Aliases:") << '\n';
    std::string list;
    for (std::size_t i = 0; i < cmd.aliases.size(); ++i) {
      if (i != 0)
        list += ", ";
      list.append(cmd.aliases[i]);
    }
    for (const std::string &line : render::detail::wrap_text(
             list, width > style.indent ? width - style.indent : width))
      os << std::string(style.indent, ' ') << painter.muted(line) << '\n';
    os << '\n';
  }

  if (!cmd.subcommands.empty()) {
    os << painter.heading("Subcommands:") << '\n';
    std::vector<help_entry> entries;
    for (const command &sub : cmd.subcommands)
      entries.push_back(
          {command_display_name(sub), std::string{sub.description}});
    render_vertical(os, entries, style, width, painter);
    os << '\n';
  }

  if (!cmd.positionals.empty()) {
    os << painter.heading("Arguments:") << '\n';
    std::vector<help_entry> entries;
    for (const positional &spec : cmd.positionals) {
      std::string left;
      left += spec.required ? '<' : '[';
      left += spec.name;
      left += spec.required ? '>' : ']';
      if (spec.variadic)
        left += "...";
      entries.push_back({std::move(left), std::string{spec.description}});
    }
    render_vertical(os, entries, style, width, painter);
    os << '\n';
  }

  os << painter.heading("Options:") << '\n';
  std::vector<help_entry> entries = option_entries(cmd.options, style);
  entries.push_back({"-h, --help", "Show this help message"});

  if (style.layout == help_layout::vertical)
    render_vertical(os, entries, style, width, painter);
  else
    render_horizontal(os, entries, style, width, painter);

  os << '\n';

  if (!cmd.epilog.empty()) {
    for (const std::string &line : render::detail::wrap_text(cmd.epilog, width))
      os << painter.muted(line) << '\n';
  }
}

} // namespace detail

inline void render_help(std::ostream &os, std::string_view program,
                        std::span<const command> commands,
                        const help_style &style = {}, std::size_t width = 0,
                        std::string_view version = {}) {
  detail::render_general_help(os, program, commands, style, width, version,
                              detail::painter_for(style, os));
}

inline void render_command_help(std::ostream &os, std::string_view program,
                                const command &cmd,
                                const help_style &style = {},
                                std::size_t width = 0) {
  detail::render_command(os, program, cmd, style, width,
                         detail::painter_for(style, os));
}

} // namespace petal
