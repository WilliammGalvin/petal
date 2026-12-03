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
// runtime. Width resolves as max_width -> COLUMNS -> ioctl(TIOCGWINSZ) -> 80;
// pass an explicit width to render_help/render_command_help for deterministic
// tests. Allowed runtime inputs are COLUMNS, NO_COLOR/TTY detection, and argv.

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <ostream>
#include <petal/input/command_spec.hpp>
#include <span>
#include <string>
#include <string_view>
#include <sys/ioctl.h>
#include <unistd.h>
#include <utility>
#include <vector>

namespace petal {
namespace detail {

inline std::size_t detected_width() noexcept {
  if (const char *columns = std::getenv("COLUMNS")) {
    char *end = nullptr;
    const unsigned long parsed = std::strtoul(columns, &end, 10);
    if (end != columns && parsed >= 20)
      return static_cast<std::size_t>(parsed);
  }

  winsize size{};
  if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0 && size.ws_col >= 20)
    return size.ws_col;

  return 80;
}

inline std::size_t resolve_width(const help_style &style,
                                 std::size_t width) noexcept {
  if (width != 0)
    return width;

  if (style.max_width != 0)
    return style.max_width;

  return detected_width();
}

inline std::vector<std::string> wrap_words(std::string_view text,
                                           std::size_t width) {
  if (width == 0)
    width = 1;

  std::vector<std::string> lines;
  std::string line;
  std::size_t pos = 0;

  while (pos < text.size()) {
    while (pos < text.size() && text[pos] == ' ')
      ++pos;

    if (pos >= text.size())
      break;

    std::size_t end = text.find(' ', pos);
    if (end == std::string_view::npos)
      end = text.size();

    const std::string_view word = text.substr(pos, end - pos);
    if (line.empty()) {
      line.assign(word);
    } else if (line.size() + 1 + word.size() <= width) {
      line.push_back(' ');
      line.append(word);
    } else {
      lines.push_back(std::move(line));
      line.assign(word);
    }

    pos = end;
  }

  if (!line.empty())
    lines.push_back(std::move(line));

  if (lines.empty())
    lines.emplace_back();

  return lines;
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

inline std::vector<help_entry>
option_entries(std::span<const option> options, const help_style &style) {
  std::vector<help_entry> entries;
  for (const option &opt : options) {
    if (has_flag(opt.flags, option_flag::hidden))
      continue;

    entries.push_back({option_synopsis(opt), option_description(opt, style)});
  }

  return entries;
}

inline void render_vertical(std::ostream &os,
                            const std::vector<help_entry> &entries,
                            const help_style &style, std::size_t width) {
  const std::size_t gap = style.column_gap == 0 ? 2 : style.column_gap;
  std::size_t left_width = 0;
  for (const help_entry &entry : entries)
    left_width = std::max(left_width, entry.left.size());

  for (const help_entry &entry : entries) {
    os << std::string(style.indent, ' ') << entry.left;

    if (entry.description.empty()) {
      os << '\n';
      continue;
    }

    const std::size_t prefix = style.indent + left_width + gap;
    if (prefix >= width) {
      os << '\n';
      const std::size_t desc_width =
          width > style.indent + 2 ? width - style.indent - 2 : 1;
      for (const std::string &line :
           wrap_words(entry.description, desc_width))
        os << std::string(style.indent + 2, ' ') << line << '\n';

      continue;
    }

    os << std::string(left_width - entry.left.size(), ' ')
       << std::string(gap, ' ');

    const std::vector<std::string> lines =
        wrap_words(entry.description, width - prefix);
    os << lines.front() << '\n';
    for (std::size_t i = 1; i < lines.size(); ++i)
      os << std::string(prefix, ' ') << lines[i] << '\n';
  }
}

inline void render_horizontal(std::ostream &os,
                              const std::vector<help_entry> &entries,
                              const help_style &style, std::size_t width) {
  if (entries.empty())
    return;

  const std::size_t gap = style.column_gap == 0 ? 2 : style.column_gap;
  std::size_t left_width = 0;
  for (const help_entry &entry : entries)
    left_width = std::max(left_width, entry.left.size());

  const std::size_t content_width =
      width > style.indent ? width - style.indent : width;
  const std::size_t min_desc = 24;
  const std::size_t min_cell = left_width + gap + min_desc;

  std::size_t columns = (content_width + gap) / (min_cell + gap);
  columns = std::max<std::size_t>(columns, 1);
  columns = std::min(columns, entries.size());

  if (columns == 1) {
    render_vertical(os, entries, style, width);
    return;
  }

  const std::size_t cell_width =
      (content_width - (columns - 1) * gap) / columns;
  if (cell_width <= left_width + gap) {
    render_vertical(os, entries, style, width);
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
        lines.push_back(entry.left);
      } else {
        const std::vector<std::string> wrapped =
            wrap_words(entry.description, desc_width);
        lines.push_back(entry.left +
                        std::string(left_width - entry.left.size() + gap, ' ') +
                        wrapped.front());
        for (std::size_t i = 1; i < wrapped.size(); ++i)
          lines.push_back(std::string(left_width + gap, ' ') + wrapped[i]);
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
          const std::size_t padding =
              cell_width > text.size() ? cell_width - text.size() : 0;
          os << std::string(padding, ' ') << std::string(gap, ' ');
        }
      }
      os << '\n';
    }
  }
}

inline std::string usage_suffix(std::string_view program,
                                const command &cmd) {
  if (!cmd.usage.empty())
    return std::string{cmd.usage};

  std::string out{program};
  out += ' ';
  out += cmd.name;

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
                                const help_style &style, std::size_t width) {
  width = resolve_width(style, width);

  os << "Usage: " << program << " <command> [args...]\n\n";
  os << "Commands:\n";

  std::size_t name_width = std::string_view{"help"}.size();
  for (const command &cmd : commands)
    name_width = std::max(name_width, cmd.name.size());

  const std::size_t gap = style.column_gap == 0 ? 2 : style.column_gap;
  const std::size_t prefix = style.indent + name_width + gap;

  const auto row = [&](std::string_view name, std::string_view description) {
    os << std::string(style.indent, ' ') << name;
    if (description.empty()) {
      os << '\n';
      return;
    }

    os << std::string(name_width - name.size() + gap, ' ');
    const std::size_t desc_width = width > prefix ? width - prefix : 1;
    const std::vector<std::string> lines =
        wrap_words(description, desc_width);
    os << lines.front() << '\n';
    for (std::size_t i = 1; i < lines.size(); ++i)
      os << std::string(prefix, ' ') << lines[i] << '\n';
  };

  for (const command &cmd : commands)
    row(cmd.name, cmd.description);

  row("help", "Show this help message");
}

inline void render_command(std::ostream &os, std::string_view program,
                           const command &cmd, const help_style &style,
                           std::size_t width) {
  width = resolve_width(style, width);

  os << "Usage: " << usage_suffix(program, cmd) << "\n\n";

  if (!cmd.description.empty()) {
    for (const std::string &line : wrap_words(cmd.description, width))
      os << line << '\n';
    os << '\n';
  }

  if (!cmd.positionals.empty()) {
    os << "Arguments:\n";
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
    render_vertical(os, entries, style, width);
    os << '\n';
  }

  os << "Options:\n";
  std::vector<help_entry> entries = option_entries(cmd.options, style);
  entries.push_back({"-h, --help", "Show this help message"});

  if (style.layout == help_layout::vertical)
    render_vertical(os, entries, style, width);
  else
    render_horizontal(os, entries, style, width);

  os << '\n';

  if (!cmd.epilog.empty()) {
    for (const std::string &line : wrap_words(cmd.epilog, width))
      os << line << '\n';
  }
}

} // namespace detail

inline void render_help(std::ostream &os, std::string_view program,
                        std::span<const command> commands,
                        const help_style &style = {},
                        std::size_t width = 0) {
  detail::render_general_help(os, program, commands, style, width);
}

inline void render_command_help(std::ostream &os, std::string_view program,
                                const command &cmd,
                                const help_style &style = {},
                                std::size_t width = 0) {
  detail::render_command(os, program, cmd, style, width);
}

} // namespace petal
