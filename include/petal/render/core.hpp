// SPDX-License-Identifier: MIT
#pragma once

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <iterator>
#include <ostream>
#include <petal/output/print.hpp>
#include <sstream>
#include <string>
#include <string_view>
#include <sys/ioctl.h>
#include <unistd.h>
#include <utility>
#include <vector>

// Compile-time customization surface for the render layer.
//
// Structure and policies are compile-time: align<alignment::center>, the
// vstack/hstack types, and node composition are template parameters, so a
// mismatched layout fails to compile. Strings, widths, and themes are runtime
// data: text contents, context::width, and the active palette flow through
// measure()/render() at runtime. repeat() factories must be deterministic and
// const-callable because both measure() and render() invoke them.
// `theme`, `spacing`, and `padding` are literal, constexpr-constructible
// values; `display_width`, wrap helpers, draw(), and render_to_string() are
// runtime (they allocate and/or touch the terminal).

namespace petal::render {

struct size {
  std::size_t width{};
  std::size_t height{};

  friend constexpr bool operator==(size, size) = default;
};

struct theme {
  style border{};
  style heading{};
  style option{};
  style description{};
  style muted{};
};

namespace themes {

inline constexpr theme plain{};

inline constexpr theme dark{
    .border = style{.fg = color::black, .bright_fg = true},
    .heading = style{.fg = color::cyan, .tm = text_modifier::bold},
    .option = style{.fg = color::yellow},
    .muted = style{.fg = color::black, .bright_fg = true},
};

// Dark text on light backgrounds: readable without bright colors.
inline constexpr theme light{
    .border = style{.fg = color::black},
    .heading = style{.fg = color::blue, .tm = text_modifier::bold},
    .option = style{.fg = color::magenta},
    .description = style{},
    .muted = style{.fg = color::black, .bright_fg = true},
};

// Maximum contrast: bright/bold on every role. Useful for demos,
// low-vision users, and washed-out presentation displays.
inline constexpr theme high_contrast{
    .border = style{.fg = color::white,
                    .bright_fg = true,
                    .tm = text_modifier::bold},
    .heading = style{.fg = color::yellow,
                     .bright_fg = true,
                     .tm = text_modifier::bold},
    .option = style{.fg = color::cyan,
                    .bright_fg = true,
                    .tm = text_modifier::bold},
    .description = style{.fg = color::white, .bright_fg = true},
    .muted = style{.fg = color::white},
};

} // namespace themes


struct context {
  std::size_t width;
  const theme &palette;
};

template <typename T>
concept renderable = requires(const T &node, const context &ctx,
                              std::ostream &out) {
  { node.measure(ctx) } -> std::convertible_to<size>;
  { node.render(ctx, out) } -> std::same_as<void>;
};

template <typename... Ts>
concept renderable_pack = (renderable<Ts> && ...);

struct spacing {
  std::size_t value{1};
};

struct padding {
  std::size_t left{};
  std::size_t right{};
  std::size_t top{};
  std::size_t bottom{};
};

enum class alignment : std::uint8_t { left, center, right };

// Approximate visible width: skips ANSI CSI sequences and counts one column
// per UTF-8 code point. Wide/combining characters are not handled yet.
inline std::size_t display_width(std::string_view text) {
  std::size_t width = 0;

  for (std::size_t i = 0; i < text.size();) {
    const unsigned char ch = static_cast<unsigned char>(text[i]);

    if (ch == 0x1BU && i + 1 < text.size() && text[i + 1] == '[') {
      i += 2;
      while (i < text.size() && !(text[i] >= '@' && text[i] <= '~'))
        ++i;
      if (i < text.size())
        ++i;
      continue;
    }

    if ((ch & 0xC0U) != 0x80U)
      ++width;

    ++i;
  }

  return width;
}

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

// Number of bytes making up the first `width` code points.
inline std::size_t bytes_for_width(std::string_view text,
                                   std::size_t width) noexcept {
  std::size_t count = 0;
  std::size_t i = 0;

  while (i < text.size() && count < width) {
    ++i;
    while (i < text.size() &&
           (static_cast<unsigned char>(text[i]) & 0xC0U) == 0x80U)
      ++i;
    ++count;
  }

  return i;
}

inline std::vector<std::string> wrap_line(std::string_view line,
                                          std::size_t width) {
  if (width == 0)
    width = 1;

  std::vector<std::string> lines;
  std::string current;
  std::size_t pos = 0;

  while (pos < line.size()) {
    while (pos < line.size() && line[pos] == ' ')
      ++pos;

    if (pos >= line.size())
      break;

    std::size_t end = line.find(' ', pos);
    if (end == std::string_view::npos)
      end = line.size();

    std::string_view word = line.substr(pos, end - pos);
    std::size_t word_width = display_width(word);

    if (current.empty()) {
      while (word_width > width) {
        const std::size_t bytes = bytes_for_width(word, width);
        if (bytes == 0)
          break;
        lines.emplace_back(word.substr(0, bytes));
        word.remove_prefix(bytes);
        word_width = display_width(word);
      }
      current.assign(word);
    } else if (display_width(current) + 1 + word_width <= width) {
      current.push_back(' ');
      current.append(word);
    } else {
      lines.push_back(std::move(current));
      current.clear();

      while (word_width > width) {
        const std::size_t bytes = bytes_for_width(word, width);
        if (bytes == 0)
          break;
        lines.emplace_back(word.substr(0, bytes));
        word.remove_prefix(bytes);
        word_width = display_width(word);
      }
      current.assign(word);
    }

    pos = end;
  }

  if (!current.empty() || lines.empty())
    lines.push_back(std::move(current));

  return lines;
}

inline std::vector<std::string> wrap_text(std::string_view text,
                                          std::size_t width) {
  std::vector<std::string> result;
  std::size_t start = 0;

  while (true) {
    const std::size_t end = text.find('\n', start);
    const std::string_view line =
        end == std::string_view::npos ? text.substr(start)
                                      : text.substr(start, end - start);

    std::vector<std::string> wrapped = wrap_line(line, width);
    result.insert(result.end(), std::make_move_iterator(wrapped.begin()),
                  std::make_move_iterator(wrapped.end()));

    if (end == std::string_view::npos)
      break;

    start = end + 1;
  }

  return result;
}

inline std::vector<std::string> split_output(std::string_view text) {
  std::vector<std::string> lines;
  if (text.empty())
    return lines;

  std::size_t start = 0;
  while (start < text.size()) {
    const std::size_t end = text.find('\n', start);
    if (end == std::string_view::npos) {
      lines.emplace_back(text.substr(start));
      break;
    }

    lines.emplace_back(text.substr(start, end - start));
    start = end + 1;
  }

  return lines;
}

inline std::size_t usable_width(std::size_t width) noexcept {
  return width == 0 ? 1 : width;
}

// Repeats `unit` until `width` display columns are covered, trimming any
// partial trailing unit. Used by box/rule/table for borders and fills.
inline std::string fill_with(std::string_view unit, std::size_t width) {
  if (unit.empty())
    unit = " ";
  if (width == 0)
    return {};

  std::string out;
  std::size_t seen = 0;
  while (seen < width) {
    out += unit;
    seen += display_width(unit);
  }

  out.resize(bytes_for_width(out, width));
  return out;
}

// Writes `chunk` wrapped in `st` when the stream supports color, otherwise
// writes it plain. Lets bordered nodes (box, rule, table) tint only their
// decoration characters while leaving content styling to the child node.
inline void write_with_style(std::ostream &out, const style &st,
                             std::string_view chunk) {
  if (!st.plain() && petal::detail::colors_enabled_for(out)) {
    petal::detail::write_style(out, st);
    out << chunk << ansi::reset;
  } else {
    out << chunk;
  }
}

} // namespace detail

struct render_options {
  std::size_t width{0};
  const theme *palette{&themes::plain};
};

template <renderable Node>
void draw(const Node &node, std::ostream &out = std::cout,
          render_options opts = {}) {
  const std::size_t width =
      opts.width != 0 ? opts.width : detail::detected_width();
  const theme &palette =
      opts.palette != nullptr ? *opts.palette : themes::plain;

  const context ctx{width, palette};
  node.render(ctx, out);
}

template <renderable Node>
std::string render_to_string(const Node &node, render_options opts = {}) {
  std::ostringstream out;
  draw(node, out, opts);
  return out.str();
}

// --- Compile-time checks: theme/spacing/padding are constexpr values. ---
static_assert(themes::plain.border.fg == color::default_fg);
static_assert(themes::plain.heading.tm == text_modifier::none);
static_assert(themes::dark.heading.fg == color::cyan);
static_assert(themes::dark.heading.tm == text_modifier::bold);
static_assert(themes::dark.option.fg == color::yellow);
static_assert(spacing{1}.value == 1);
static_assert(padding{.left = 1}.left == 1);

} // namespace petal::render
