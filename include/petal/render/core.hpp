// SPDX-License-Identifier: MIT
#pragma once

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <iterator>
#include <optional>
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
  // Whether styled output may carry ANSI color. draw() sets this once from
  // the destination stream (or an explicit render_options::color override),
  // so nested nodes keep their styling even though they render through
  // intermediate buffers. Hand-built contexts default to color-enabled.
  bool color{true};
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

// Visible width: skips ANSI CSI sequences, counts East Asian wide and
// emoji as 2 columns and combining/zero-width marks as 0. Other code points
// count as 1 column; C0/C1 controls count as 0.
inline std::size_t codepoint_width(char32_t cp) noexcept {
  if (cp == 0)
    return 0;
  if (cp < 0x20U || (cp >= 0x7FU && cp < 0xA0U))
    return 0;
  // Zero-width: combining marks, variation selectors, joiners.
  if ((cp >= 0x0300U && cp <= 0x036FU) || (cp >= 0x0483U && cp <= 0x0489U) ||
      (cp >= 0x0591U && cp <= 0x05BDU) || cp == 0x05BFU ||
      (cp >= 0x05C1U && cp <= 0x05C2U) || (cp >= 0x05C4U && cp <= 0x05C5U) ||
      cp == 0x05C7U || (cp >= 0x0610U && cp <= 0x061AU) ||
      (cp >= 0x064BU && cp <= 0x065FU) || cp == 0x0670U ||
      (cp >= 0x06D6U && cp <= 0x06DCU) || (cp >= 0x06DFU && cp <= 0x06E4U) ||
      (cp >= 0x06E7U && cp <= 0x06E8U) || (cp >= 0x06EAU && cp <= 0x06EDU) ||
      (cp >= 0x0900U && cp <= 0x0903U) || (cp >= 0x093AU && cp <= 0x094FU) ||
      (cp >= 0x0955U && cp <= 0x0957U) || (cp >= 0x0962U && cp <= 0x0963U) ||
      (cp >= 0x0E31U && cp <= 0x0E3AU) || (cp >= 0x0E47U && cp <= 0x0E4EU) ||
      (cp >= 0x0F71U && cp <= 0x0F84U) || (cp >= 0x0F86U && cp <= 0x0F87U) ||
      (cp >= 0x0F8DU && cp <= 0x0F97U) || (cp >= 0x0F99U && cp <= 0x0FBCU) ||
      cp == 0x0FC6U || (cp >= 0x102BU && cp <= 0x103EU) ||
      (cp >= 0x20D0U && cp <= 0x20FFU) || (cp >= 0xFE00U && cp <= 0xFE0FU) ||
      (cp >= 0xFE20U && cp <= 0xFE2FU) || cp == 0x200BU || cp == 0x200CU ||
      cp == 0x200DU || cp == 0x200EU || cp == 0x200FU || cp == 0x2060U ||
      cp == 0xFEFFU || (cp >= 0xE0100U && cp <= 0xE01EFU))
    return 0;
  // Wide: East Asian wide/fullwidth, CJK, Hangul, emoji blocks.
  if ((cp >= 0x1100U && cp <= 0x115FU) || (cp >= 0x231AU && cp <= 0x231BU) ||
      (cp >= 0x2329U && cp <= 0x232AU) || (cp >= 0x2E80U && cp <= 0x303EU) ||
      (cp >= 0x3041U && cp <= 0x33FFU) || (cp >= 0x3400U && cp <= 0x4DBFU) ||
      (cp >= 0x4E00U && cp <= 0xA4CFU) || (cp >= 0xA960U && cp <= 0xA97CU) ||
      (cp >= 0xAC00U && cp <= 0xD7A3U) || (cp >= 0xF900U && cp <= 0xFAFFU) ||
      (cp >= 0xFE10U && cp <= 0xFE19U) || (cp >= 0xFE30U && cp <= 0xFE4FU) ||
      (cp >= 0xFF00U && cp <= 0xFF60U) || (cp >= 0xFFE0U && cp <= 0xFFE6U) ||
      (cp >= 0x20000U && cp <= 0x2FFFDUL) ||
      (cp >= 0x30000U && cp <= 0x3FFFDUL) ||
      (cp >= 0x1F300U && cp <= 0x1FAFFU) ||
      (cp >= 0x2600U && cp <= 0x27BFU) || (cp >= 0x2B00U && cp <= 0x2BFFU))
    return 2;
  return 1;
}

inline char32_t decode_utf8_at(std::string_view text, std::size_t i,
                               std::size_t &length) noexcept {
  const auto c0 = static_cast<unsigned char>(text[i]);
  if (c0 < 0x80U) {
    length = 1;
    return c0;
  }
  std::size_t expected = 0;
  char32_t cp = 0;
  if ((c0 & 0xE0U) == 0xC0U) {
    expected = 2;
    cp = c0 & 0x1FU;
  } else if ((c0 & 0xF0U) == 0xE0U) {
    expected = 3;
    cp = c0 & 0x0FU;
  } else if ((c0 & 0xF8U) == 0xF0U) {
    expected = 4;
    cp = c0 & 0x07U;
  } else {
    length = 1;
    return 0xFFFDU;
  }
  if (i + expected > text.size()) {
    length = 1;
    return 0xFFFDU;
  }
  for (std::size_t k = 1; k < expected; ++k) {
    const auto cc = static_cast<unsigned char>(text[i + k]);
    if ((cc & 0xC0U) != 0x80U) {
      length = 1;
      return 0xFFFDU;
    }
    cp = (cp << 6U) | (cc & 0x3FU);
  }
  length = expected;
  return cp;
}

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

    std::size_t length = 1;
    const char32_t cp = decode_utf8_at(text, i, length);
    width += codepoint_width(cp);
    i += length;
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

// Number of bytes making up the first `width` display columns.
inline std::size_t bytes_for_width(std::string_view text,
                                   std::size_t width) noexcept {
  std::size_t columns = 0;
  std::size_t i = 0;

  while (i < text.size() && columns < width) {
    const unsigned char ch = static_cast<unsigned char>(text[i]);
    if (ch == 0x1BU && i + 1 < text.size() && text[i + 1] == '[') {
      std::size_t j = i + 2;
      while (j < text.size() && !(text[j] >= '@' && text[j] <= '~'))
        ++j;
      if (j < text.size())
        ++j;
      i = j;
      continue;
    }
    std::size_t length = 1;
    const char32_t cp = decode_utf8_at(text, i, length);
    const std::size_t w = codepoint_width(cp);
    if (columns + w > width)
      break;
    columns += w;
    i += length;
    if (w == 0 && length == 1) {
      // Avoid stalling on zero-width single bytes; they still consume input.
    }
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

  if (display_width(unit) == 0)
    return std::string(width, ' ');

  std::string out;
  std::size_t seen = 0;
  while (seen < width) {
    out += unit;
    seen += display_width(unit);
  }

  out.resize(bytes_for_width(out, width));
  return out;
}

// Writes `chunk` wrapped in `st` when color is enabled, otherwise
// writes it plain. Lets bordered nodes (box, rule, table) tint only their
// decoration characters while leaving content styling to the child node.
// The 3-argument overload sniffs the stream directly; render nodes pass
// the context decision so styling survives intermediate buffers.
inline void write_with_style(std::ostream &out, const style &st,
                             std::string_view chunk, bool color) {
  if (!st.plain() && color) {
    petal::detail::write_style(out, st);
    out << chunk << ansi::reset;
  } else {
    out << chunk;
  }
}

inline void write_with_style(std::ostream &out, const style &st,
                             std::string_view chunk) {
  const bool color = petal::detail::colors_enabled_for(out);
  write_with_style(out, st, chunk, color);
}

} // namespace detail

struct render_options {
  std::size_t width{0};
  const theme *palette{&themes::plain};
  // Color override: nullopt auto-detects from the stream (TTY and no
  // NO_COLOR). Set explicitly to force color on (e.g. piped previews) or
  // off regardless of the destination.
  std::optional<bool> color;
};

template <renderable Node>
void draw(const Node &node, std::ostream &out = std::cout,
          render_options opts = {}) {
  const std::size_t width =
      opts.width != 0 ? opts.width : detail::detected_width();
  const theme &palette =
      opts.palette != nullptr ? *opts.palette : themes::plain;
  const bool color =
      opts.color.value_or(petal::detail::colors_enabled_for(out));

  const context ctx{width, palette, color};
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
