// SPDX-License-Identifier: MIT
#pragma once

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <iterator>
#include <optional>
#include <ostream>
#include <petal/output/print.hpp>
#include <petal/platform/terminal.hpp>
#include <sstream>
#include <string>
#include <string_view>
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
    .border = style{.fg = color::bright_black},
    .heading = style{.fg = color::cyan, .tm = text_modifier::bold},
    .option = style{.fg = color::yellow},
    .muted = style{.fg = color::bright_black},
};

// Dark text on light backgrounds: readable without bright colors.
inline constexpr theme light{
    .border = style{.fg = color::black},
    .heading = style{.fg = color::blue, .tm = text_modifier::bold},
    .option = style{.fg = color::magenta},
    .description = style{},
    .muted = style{.fg = color::bright_black},
};

// Maximum contrast: bright/bold on every role. Useful for demos,
// low-vision users, and washed-out presentation displays.
inline constexpr theme high_contrast{
    .border = style{.fg = color::bright_white, .tm = text_modifier::bold},
    .heading = style{.fg = color::bright_yellow, .tm = text_modifier::bold},
    .option = style{.fg = color::bright_cyan, .tm = text_modifier::bold},
    .description = style{.fg = color::bright_white},
    .muted = style{.fg = color::white},
};

} // namespace themes

struct context {
  std::size_t width;
  const theme &palette;
  // Color profile for styled output. draw() sets this once from the
  // destination stream (or an explicit render_options::profile), so
  // nested nodes keep their styling even though they render through
  // intermediate buffers. Hand-built contexts default to ansi16.
  color_profile profile{color_profile::ansi16};
  // Whether decorations (bold/underline/etc.) may be emitted. Profile
  // none suppresses colors only; decorations additionally go off for
  // TERM=dumb/unknown and for non-TTY streams without a force.
  bool decorations{true};
};

template <typename T>
concept renderable =
    requires(const T &node, const context &ctx, std::ostream &out) {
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
      (cp >= 0x1F1E6U && cp <= 0x1F1FFU) ||
      (cp >= 0x1F300U && cp <= 0x1FAFFU) || (cp >= 0x2600U && cp <= 0x27BFU) ||
      (cp >= 0x2B00U && cp <= 0x2BFFU))
    return 2;
  return 1;
}

// Strict UTF-8 decoding matching the console input decoder: lead bytes
// C0/C1 and F5-FF are rejected, continuations must be well-formed, and
// overlong forms, surrogates, and values above U+10FFFF decode to the
// replacement character. A structurally complete but invalid sequence
// consumes its full expected length as one replacement character; a
// truncated or malformed sequence consumes one byte.
inline char32_t decode_utf8_at(std::string_view text, std::size_t i,
                               std::size_t &length) noexcept {
  const auto c0 = static_cast<unsigned char>(text[i]);
  if (c0 < 0x80U) {
    length = 1;
    return c0;
  }
  std::size_t expected = 0;
  char32_t cp = 0;
  char32_t shortest = 0;
  if (c0 >= 0xC2U && c0 <= 0xDFU) {
    expected = 2;
    shortest = 0x80U;
    cp = c0 & 0x1FU;
  } else if (c0 >= 0xE0U && c0 <= 0xEFU) {
    expected = 3;
    shortest = 0x800U;
    cp = c0 & 0x0FU;
  } else if (c0 >= 0xF0U && c0 <= 0xF4U) {
    expected = 4;
    shortest = 0x10000U;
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
  if (cp < shortest || cp > 0x10FFFFU || (cp >= 0xD800U && cp <= 0xDFFFU))
    return 0xFFFDU;
  return cp;
}

namespace detail {

inline constexpr std::size_t tab_width = 8;

inline std::size_t tab_advance(std::size_t column) noexcept {
  return tab_width - (column % tab_width);
}

inline bool is_escape_introducer(char ch) noexcept {
  return ch == '[' || ch == ']' || ch == '_' || ch == 'P' || ch == 'X';
}

inline bool at_escape_sequence(std::string_view text,
                               std::size_t pos) noexcept {
  return pos + 1 < text.size() &&
         static_cast<unsigned char>(text[pos]) == 0x1BU &&
         is_escape_introducer(text[pos + 1]);
}

// Byte index just past the escape sequence starting at `pos` (which must
// satisfy at_escape_sequence). CSI ends at its final byte (@-~); OSC
// ends at BEL or ST (ESC \); APC/DCS/SOS end at ST. Unterminated
// sequences run to the end of the text.
inline std::size_t skip_escape_sequence(std::string_view text,
                                        std::size_t pos) noexcept {
  const char introducer = text[pos + 1];
  std::size_t i = pos + 2;

  if (introducer == '[') {
    while (i < text.size() && !(text[i] >= '@' && text[i] <= '~'))
      ++i;
    return i < text.size() ? i + 1 : i;
  }

  if (introducer == ']') {
    while (i < text.size()) {
      if (text[i] == '\a')
        return i + 1;
      if (static_cast<unsigned char>(text[i]) == 0x1BU && i + 1 < text.size() &&
          text[i + 1] == '\\')
        return i + 2;
      ++i;
    }
    return i;
  }

  while (i < text.size()) {
    if (static_cast<unsigned char>(text[i]) == 0x1BU && i + 1 < text.size() &&
        text[i + 1] == '\\')
      return i + 2;
    ++i;
  }
  return i;
}

constexpr bool is_regional_indicator(char32_t cp) noexcept {
  return cp >= 0x1F1E6U && cp <= 0x1F1FFU;
}

constexpr bool is_emoji_modifier(char32_t cp) noexcept {
  return cp >= 0x1F3FBU && cp <= 0x1F3FFU;
}

struct cluster_span {
  std::size_t end{};
  std::size_t width{};
};

// Grapheme-lite clustering: the cluster starting at `start` (which must
// not be an escape sequence or a tab; callers handle both) spans its
// base code point plus following zero-width extenders (combining marks,
// variation selectors), emoji skin-tone modifiers, a regional-indicator
// pair partner, and whole ZWJ-joined sequences. The cluster counts
// once, at its base code point's width.
inline cluster_span next_cluster(std::string_view text,
                                 std::size_t start) noexcept {
  std::size_t length = 1;
  const char32_t first = decode_utf8_at(text, start, length);
  std::size_t cursor = start + length;
  const std::size_t width = codepoint_width(first);

  const auto peek = [&](std::size_t &peek_length) -> char32_t {
    peek_length = 1;
    return decode_utf8_at(text, cursor, peek_length);
  };

  if (is_regional_indicator(first) && cursor < text.size() &&
      !at_escape_sequence(text, cursor)) {
    std::size_t partner_length = 1;
    if (is_regional_indicator(peek(partner_length)))
      cursor += partner_length;
  }

  while (cursor < text.size() && !at_escape_sequence(text, cursor)) {
    std::size_t next_length = 1;
    const char32_t next = peek(next_length);

    if (next == U'\t')
      break;

    if (next == 0x200DU) {
      cursor += next_length;
      if (cursor < text.size() && !at_escape_sequence(text, cursor) &&
          text[cursor] != '\t') {
        std::size_t joined_length = 1;
        decode_utf8_at(text, cursor, joined_length);
        cursor += joined_length;
      }
      continue;
    }

    if (is_emoji_modifier(next) || codepoint_width(next) == 0) {
      cursor += next_length;
      continue;
    }

    break;
  }

  return cluster_span{cursor, width};
}

} // namespace detail

// Visible width: skips ANSI escape sequences (CSI, OSC, APC, DCS, SOS),
// counts grapheme-lite clusters once (ZWJ sequences, regional-indicator
// flag pairs, skin-tone modifiers, variation selectors; see
// detail::next_cluster), expands tabs to the next multiple-of-8 column,
// counts East Asian wide and emoji as 2 columns and combining/zero-width
// marks as 0. Other code points count as 1 column; C0/C1 controls count
// as 0.
inline std::size_t display_width(std::string_view text) {
  std::size_t width = 0;

  for (std::size_t i = 0; i < text.size();) {
    if (detail::at_escape_sequence(text, i)) {
      i = detail::skip_escape_sequence(text, i);
      continue;
    }

    if (text[i] == '\t') {
      width += detail::tab_advance(width);
      ++i;
      continue;
    }

    const detail::cluster_span cluster = detail::next_cluster(text, i);
    width += cluster.width;
    i = cluster.end;
  }

  return width;
}

namespace detail {

// Historical stdout-based detection shared with help rendering: the
// platform seam owns the COLUMNS -> ioctl -> 80 precedence.
inline std::size_t detected_width() noexcept {
  return platform::terminal_size(std::cout).width;
}

// Number of bytes making up the first `width` display columns. Escape
// sequences count zero and are included whole; grapheme clusters are
// never split (a cluster is included only when it fits entirely); a tab
// counts to the next multiple-of-8 column and is included only when it
// fits entirely.
inline std::size_t bytes_for_width(std::string_view text,
                                   std::size_t width) noexcept {
  std::size_t columns = 0;
  std::size_t i = 0;

  while (i < text.size() && columns < width) {
    if (at_escape_sequence(text, i)) {
      i = skip_escape_sequence(text, i);
      continue;
    }

    if (text[i] == '\t') {
      const std::size_t advance = tab_advance(columns);
      if (columns + advance > width)
        break;
      columns += advance;
      ++i;
      continue;
    }

    const cluster_span cluster = next_cluster(text, i);
    if (columns + cluster.width > width)
      break;
    columns += cluster.width;
    i = cluster.end;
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
    const std::string_view line = end == std::string_view::npos
                                      ? text.substr(start)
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

// Writes `chunk` wrapped in `st` when the profile/decorations policy
// emits anything for it, otherwise writes it plain. Lets bordered nodes
// (box, rule, table) tint only their decoration characters while
// leaving content styling to the child node. The 3-argument overload
// sniffs the stream directly; render nodes pass the context decision so
// styling survives intermediate buffers.
inline void write_with_style(std::ostream &out, const style &st,
                             std::string_view chunk, color_profile profile,
                             bool decorations) {
  if (petal::detail::style_emits(st, profile, decorations)) {
    petal::detail::write_style(out, st, profile, decorations);
    out << chunk << ansi::reset;
  } else {
    out << chunk;
  }
}

inline void write_with_style(std::ostream &out, const style &st,
                             std::string_view chunk) {
  const color_detection detection = detect_color_for_stream(out);
  write_with_style(out, st, chunk, detection.profile, detection.decorations);
}

} // namespace detail

struct render_options {
  std::size_t width{0};
  const theme *palette{&themes::plain};
  // Profile override: nullopt auto-detects from the destination stream
  // (environment, TTY, platform; see detect_color()). Set explicitly to
  // force a profile regardless of the destination (e.g. piped previews
  // or none for plain snapshots).
  std::optional<color_profile> profile;
};

template <renderable Node>
void draw(const Node &node, std::ostream &out = std::cout,
          render_options opts = {}) {
  const std::size_t width =
      opts.width != 0 ? opts.width : detail::detected_width();
  const theme &palette =
      opts.palette != nullptr ? *opts.palette : themes::plain;
  const color_detection detection = opts.profile.has_value()
                                        ? color_detection{*opts.profile, true}
                                        : detect_color_for_stream(out);

  const context ctx{width, palette, detection.profile, detection.decorations};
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
