#pragma once

// ASCII-art banner node: renders text in a built-in 5x5 block font with no
// external data files. Only word-level wrapping is performed, so a single
// word wider than `context.width` may overflow; `measure` reports the true
// size either way.
//
// ```cpp
// namespace r = petal::render;
// r::draw(r::banner("PETAL"), std::cout, {.width = 40});
// ```

#include <array>
#include <cstddef>
#include <ostream>
#include <petal/render/core.hpp>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace petal::render {

namespace detail {

inline std::array<std::string_view, 5> banner_glyph(char c) noexcept {
  switch (c) {
  case 'A':
    return {" ### ", "#   #", "#####", "#   #", "#   #"};
  case 'B':
    return {"#### ", "#   #", "#### ", "#   #", "#### "};
  case 'C':
    return {" ####", "#    ", "#    ", "#    ", " ####"};
  case 'D':
    return {"#### ", "#   #", "#   #", "#   #", "#### "};
  case 'E':
    return {"#####", "#    ", "#### ", "#    ", "#####"};
  case 'F':
    return {"#####", "#    ", "#### ", "#    ", "#    "};
  case 'G':
    return {" ####", "#    ", "#  ##", "#   #", " ### "};
  case 'H':
    return {"#   #", "#   #", "#####", "#   #", "#   #"};
  case 'I':
    return {"#####", "  #  ", "  #  ", "  #  ", "#####"};
  case 'J':
    return {"  ###", "   # ", "   # ", "#  # ", " ##  "};
  case 'K':
    return {"#   #", "#  # ", "###  ", "#  # ", "#   #"};
  case 'L':
    return {"#    ", "#    ", "#    ", "#    ", "#####"};
  case 'M':
    return {"#   #", "## ##", "# # #", "#   #", "#   #"};
  case 'N':
    return {"#   #", "##  #", "# # #", "#  ##", "#   #"};
  case 'O':
    return {" ### ", "#   #", "#   #", "#   #", " ### "};
  case 'P':
    return {"#### ", "#   #", "#### ", "#    ", "#    "};
  case 'Q':
    return {" ### ", "#   #", "#   #", "#  ##", " ## #"};
  case 'R':
    return {"#### ", "#   #", "###  ", "#  # ", "#   #"};
  case 'S':
    return {" ####", "#    ", " ### ", "    #", "#### "};
  case 'T':
    return {"#####", "  #  ", "  #  ", "  #  ", "  #  "};
  case 'U':
    return {"#   #", "#   #", "#   #", "#   #", " ### "};
  case 'V':
    return {"#   #", "#   #", "#   #", " # # ", "  #  "};
  case 'W':
    return {"#   #", "#   #", "# # #", "## ##", "#   #"};
  case 'X':
    return {"#   #", "#   #", " ### ", "#   #", "#   #"};
  case 'Y':
    return {"#   #", "#   #", " ### ", "  #  ", "  #  "};
  case 'Z':
    return {"#####", "   # ", "  #  ", " #   ", "#####"};
  case '0':
    return {" ### ", "#  ##", "# # #", "##  #", " ### "};
  case '1':
    return {"  #  ", " ##  ", "  #  ", "  #  ", " ### "};
  case '2':
    return {" ### ", "#   #", "  ## ", " #   ", "#####"};
  case '3':
    return {"#### ", "    #", " ### ", "    #", "#### "};
  case '4':
    return {"   # ", "  ## ", " # # ", "#####", "   # "};
  case '5':
    return {"#####", "#    ", "#### ", "    #", "#### "};
  case '6':
    return {" ### ", "#    ", "#### ", "#   #", " ### "};
  case '7':
    return {"#####", "    #", "   # ", "  #  ", " #   "};
  case '8':
    return {" ### ", "#   #", " ### ", "#   #", " ### "};
  case '9':
    return {" ### ", "#   #", " ####", "    #", " ### "};
  case '-':
    return {"     ", "     ", "#####", "     ", "     "};
  case '_':
    return {"     ", "     ", "     ", "     ", "#####"};
  case '!':
    return {"  #  ", "  #  ", "  #  ", "     ", "  #  "};
  case '?':
    return {" ### ", "#   #", "  ## ", "     ", "  #  "};
  case '.':
    return {"     ", "     ", "     ", "     ", "  #  "};
  case ',':
    return {"     ", "     ", "     ", "  #  ", " #   "};
  case ':':
    return {"     ", "  #  ", "     ", "  #  ", "     "};
  case '\'':
    return {"  #  ", "  #  ", "     ", "     ", "     "};
  case '"':
    return {" # # ", " # # ", "     ", "     ", "     "};
  case '+':
    return {"     ", "  #  ", "#####", "  #  ", "     "};
  case '/':
    return {"    #", "    #", "   # ", "  #  ", " #   "};
  case '=':
    return {"     ", "#####", "     ", "#####", "     "};
  case '(':
    return {"   # ", "  #  ", "  #  ", "  #  ", "   # "};
  case ')':
    return {" #   ", "  #  ", "  #  ", "  #  ", " #   "};
  case '%':
    return {"#   #", "#  # ", "  #  ", " #  #", "#   #"};
  case '|':
    return {"  #  ", "  #  ", "  #  ", "  #  ", "  #  "};
  case ' ':
  default:
    return {"     ", "     ", "     ", "     ", "     "};
  }
}

inline char banner_upper(char c) noexcept {
  return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
}

} // namespace detail

struct banner_options {
  // Glyph stroke character replacing the font's '#'.
  char fill{'#'};
  // Banner color. Plain (the default) falls back to
  // `context.palette.heading`.
  style accent{};
  // Blank columns between glyphs of a word.
  std::size_t glyph_gap{1};
  // Blank columns between words on the same line.
  std::size_t word_gap{3};
};

class banner_node {
public:
  explicit banner_node(std::string value, banner_options opts = {})
      : _value(std::move(value)), _opts(opts) {}

  size measure(const context &ctx) const {
    std::size_t width = 0;
    std::size_t rows = 0;
    for (const std::string &line : _wrapped(ctx.width)) {
      for (const std::string &row : _line_rows(line)) {
        width = std::max(width, display_width(row));
        ++rows;
      }
    }
    return {width, rows};
  }

  void render(const context &ctx, std::ostream &out) const {
    const style accent =
        _opts.accent.plain() ? ctx.palette.heading : _opts.accent;
    const bool styled =
        !accent.plain() && petal::detail::colors_enabled_for(out);

    for (const std::string &line : _wrapped(ctx.width)) {
      for (const std::string &row : _line_rows(line)) {
        if (styled) {
          petal::detail::write_style(out, accent);
          out << row << ansi::reset;
        } else {
          out << row;
        }
        out << '\n';
      }
    }
  }

private:
  // Word width in banner columns (glyphs joined by glyph_gap).
  std::size_t _word_width(std::string_view word) const noexcept {
    if (word.empty())
      return 0;
    return word.size() * 5 + (word.size() - 1) * _opts.glyph_gap;
  }

  // The five rendered rows for one wrapped line, trailing blanks trimmed.
  // Words are joined with word_gap blanks (a space is a separator, not a
  // glyph), matching the widths computed by _wrapped. Shared by measure
  // and render so the reported size always matches.
  std::array<std::string, 5> _line_rows(const std::string &line) const {
    std::array<std::string, 5> rows{};

    std::size_t pos = 0;
    bool first_word = true;
    while (pos < line.size()) {
      while (pos < line.size() && line[pos] == ' ')
        ++pos;
      if (pos >= line.size())
        break;
      std::size_t end = line.find(' ', pos);
      if (end == std::string::npos)
        end = line.size();

      for (std::string &row : rows) {
        if (!first_word)
          row.append(_opts.word_gap, ' ');
      }
      first_word = false;

      for (std::size_t i = pos; i < end; ++i) {
        const auto glyph = detail::banner_glyph(detail::banner_upper(line[i]));
        for (std::size_t row = 0; row < 5; ++row) {
          if (i > pos)
            rows[row].append(_opts.glyph_gap, ' ');
          for (const char ch : glyph[row])
            rows[row].push_back(ch == '#' ? _opts.fill : ch);
        }
      }
      pos = end;
    }

    for (std::string &row : rows) {
      const std::size_t last = row.find_last_not_of(' ');
      if (last == std::string::npos)
        row.clear();
      else
        row.resize(last + 1);
    }
    return rows;
  }

  // Greedy word wrap; '\n' forces a line break. Each entry holds the raw
  // characters of one banner line (single spaces between words). An empty
  // value yields no lines; an empty paragraph yields one blank line.
  std::vector<std::string> _wrapped(std::size_t outer) const {
    std::vector<std::string> lines;
    if (_value.empty())
      return lines;

    std::size_t pos = 0;
    while (true) {
      const std::size_t end = _value.find('\n', pos);
      const std::string_view paragraph =
          end == std::string_view::npos ? std::string_view{_value}.substr(pos)
                                        : std::string_view{_value}.substr(
                                              pos, end - pos);

      std::string current;
      std::size_t current_width = 0;
      bool any_word = false;

      std::size_t word_pos = 0;
      while (word_pos < paragraph.size()) {
        while (word_pos < paragraph.size() && paragraph[word_pos] == ' ')
          ++word_pos;
        if (word_pos >= paragraph.size())
          break;
        std::size_t word_end = paragraph.find(' ', word_pos);
        if (word_end == std::string_view::npos)
          word_end = paragraph.size();
        const std::string_view word =
            paragraph.substr(word_pos, word_end - word_pos);

        const std::size_t width = _word_width(word);
        if (!current.empty() &&
            current_width + _opts.word_gap + width > outer) {
          lines.push_back(current);
          current.clear();
          current_width = 0;
        }
        if (!current.empty()) {
          current.push_back(' ');
          current_width += _opts.word_gap;
        }
        current.append(word);
        current_width += width;
        any_word = true;
        word_pos = word_end;
      }

      if (!any_word)
        lines.emplace_back();
      else if (!current.empty())
        lines.push_back(current);

      if (end == std::string_view::npos)
        break;
      pos = end + 1;
    }

    return lines;
  }

  std::string _value;
  banner_options _opts;
};

inline banner_node banner(std::string value, banner_options opts = {}) {
  return banner_node{std::move(value), opts};
}

inline banner_node banner(std::string value, style accent) {
  banner_options opts;
  opts.accent = accent;
  return banner_node{std::move(value), opts};
}

} // namespace petal::render
