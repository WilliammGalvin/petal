#pragma once

// Grid table node: rows of single-line string cells with per-column width
// and alignment, an optional styled header row, and optional borders.
//
// ```cpp
// namespace r = petal::render;
// auto node = r::table({{"name", "age"}, {"ada", "36"}},
//                      {.header = true});
// r::draw(node, std::cout, {.width = 20});
// // ┌──────┬─────┐
// // │ name │ age │
// // ├──────┼─────┤
// // │ ada  │ 36  │
// // └──────┴─────┘
// ```
//
// Cells wrap to the column width when the table would exceed
// `context.width`, so tables always fit the terminal.

#include <algorithm>
#include <cstddef>
#include <ostream>
#include <petal/render/box.hpp>
#include <petal/render/core.hpp>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace petal::render {

struct column_options {
  alignment align{alignment::left};
  // 0 means "size to content". Otherwise the column wraps to this width.
  std::size_t width{0};
};

struct table_options {
  // Treat the first row as a header (styled + separated from the body).
  bool header{false};
  // Full grid borders. When false, columns are separated by two spaces and
  // the header (if any) gets a plain dash underline.
  bool borders{true};
  // Glyph set for the grid when `borders` is on (single-line by default,
  // which renders byte-identically to the historical hard-coded glyphs).
  // Ignored when `borders` is false.
  border_style border{border_style::single};
  // Header text style, applied only when the stream supports color.
  style header_style{.tm = text_modifier::bold};
  // Border/underline color. Plain (the default) falls back to
  // `context.palette.border`.
  style accent{};
  // Spaces on each side of a cell when borders are on.
  std::size_t cell_pad{1};
};

// Table glyph sets reuse the box border glyphs, extended with the
// junction glyphs a grid needs (tees and crosses).
using table_glyphs = border_glyphs;

inline constexpr table_glyphs glyphs_for_table(border_style which) noexcept {
  return glyphs_for(which);
}

class table_node {
public:
  table_node(std::vector<std::vector<std::string>> rows,
             std::vector<column_options> columns, table_options opts)
      : _rows(std::move(rows)), _columns(std::move(columns)),
        _opts(std::move(opts)) {}

  table_node(std::vector<std::vector<std::string>> rows, table_options opts)
      : _rows(std::move(rows)), _opts(std::move(opts)) {}

  size measure(const context &ctx) const {
    const layout planned = _plan(ctx.width);
    return {planned.width, planned.height};
  }

  void render(const context &ctx, std::ostream &out) const {
    if (_rows.empty())
      return;
    const layout planned = _plan(ctx.width);
    const style border =
        _opts.accent.plain() ? ctx.palette.border : _opts.accent;
    const table_glyphs glyphs = glyphs_for_table(_opts.border);

    if (_opts.borders)
      _render_edge(out, ctx.profile, ctx.decorations, border, planned, glyphs,
                   glyphs.top_left, glyphs.top_tee, glyphs.top_right);

    for (std::size_t r = 0; r < _rows.size(); ++r) {
      _render_row(out, ctx, border, planned, r, glyphs);
      if (!_opts.borders) {
        if (_opts.header && r == 0 && _rows.size() > 1)
          _render_plain_underline(out, ctx.profile, ctx.decorations, border,
                                  planned.width);
        continue;
      }
      if (r + 1 == _rows.size()) {
        _render_edge(out, ctx.profile, ctx.decorations, border, planned, glyphs,
                     glyphs.bottom_left, glyphs.bottom_tee,
                     glyphs.bottom_right);
      } else {
        _render_edge(out, ctx.profile, ctx.decorations, border, planned, glyphs,
                     glyphs.left_tee, glyphs.cross, glyphs.right_tee);
      }
    }
  }

private:
  struct layout {
    std::vector<std::size_t> widths;
    // cells[row][col] = wrapped lines for that cell.
    std::vector<std::vector<std::vector<std::string>>> cells;
    std::vector<std::size_t> heights;
    std::size_t width{0};
    std::size_t height{0};
  };

  std::size_t _column_count() const noexcept {
    std::size_t count = 0;
    for (const auto &row : _rows)
      count = std::max(count, row.size());
    return count;
  }

  layout _plan(std::size_t outer) const {
    layout planned;
    const std::size_t cols = _column_count();
    if (cols == 0 || _rows.empty())
      return planned;

    std::vector<std::size_t> widths(cols, 1);
    std::vector<bool> fixed(cols, false);

    std::size_t chrome = 0;
    if (_opts.borders)
      chrome = (cols + 1) + cols * 2 * _opts.cell_pad;
    else if (cols > 1)
      chrome = (cols - 1) * 2;

    std::size_t available = outer > chrome ? outer - chrome : cols;

    // Fixed columns claim their share first.
    std::size_t claimed = 0;
    std::size_t auto_count = 0;
    for (std::size_t c = 0; c < cols; ++c) {
      const std::size_t want = c < _columns.size() ? _columns[c].width : 0;
      if (want > 0) {
        widths[c] = std::max<std::size_t>(want, 1);
        fixed[c] = true;
        claimed += widths[c];
      } else {
        ++auto_count;
      }
    }

    // Natural widths from the widest cell in each auto column.
    std::vector<std::size_t> natural(cols, 1);
    for (std::size_t c = 0; c < cols; ++c) {
      if (fixed[c])
        continue;
      std::size_t best = 1;
      for (const auto &row : _rows) {
        const std::string_view cell =
            c < row.size() ? std::string_view{row[c]} : std::string_view{};
        best = std::max(best, display_width(cell));
        if (best == 0)
          best = 1;
      }
      natural[c] = best;
    }

    std::size_t auto_budget =
        available > claimed ? available - claimed : auto_count;
    if (auto_budget < auto_count)
      auto_budget = auto_count;

    std::size_t natural_total = 0;
    for (std::size_t c = 0; c < cols; ++c)
      if (!fixed[c])
        natural_total += natural[c];

    if (natural_total <= auto_budget) {
      for (std::size_t c = 0; c < cols; ++c)
        if (!fixed[c])
          widths[c] = natural[c];
    } else {
      // Shrink auto columns proportionally, keeping at least 1 column.
      std::size_t budget = auto_budget;
      std::size_t remaining_total = natural_total;
      std::size_t remaining = auto_count;
      for (std::size_t c = 0; c < cols; ++c) {
        if (fixed[c])
          continue;
        std::size_t take = 1;
        if (remaining_total > 0 && remaining > 0)
          take = (natural[c] * budget) / remaining_total;
        take = std::clamp(take, std::size_t{1},
                          budget >= remaining ? budget - (remaining - 1)
                                              : std::size_t{1});
        widths[c] = take;
        budget -= take;
        remaining_total -= natural[c];
        --remaining;
      }
    }

    // If fixed columns overflow the terminal, scale everything down.
    std::size_t total = 0;
    for (const std::size_t w : widths)
      total += w;
    if (total > available && total > 0) {
      std::size_t budget = available < cols ? cols : available;
      for (std::size_t c = 0; c < cols; ++c) {
        if (c + 1 == cols) {
          widths[c] = std::max<std::size_t>(budget, 1);
          break;
        }
        std::size_t take = (widths[c] * available) / total;
        take = std::clamp(take, std::size_t{1},
                          budget > cols - c - 1 ? budget - (cols - c - 1)
                                                : std::size_t{1});
        widths[c] = take;
        budget -= take;
      }
      total = 0;
      for (const std::size_t w : widths)
        total += w;
    }

    planned.widths = widths;
    planned.width = total + chrome;

    planned.cells.resize(_rows.size());
    planned.heights.assign(_rows.size(), 1);
    for (std::size_t r = 0; r < _rows.size(); ++r) {
      planned.cells[r].resize(cols);
      std::size_t row_height = 1;
      for (std::size_t c = 0; c < cols; ++c) {
        const std::string_view cell = c < _rows[r].size()
                                          ? std::string_view{_rows[r][c]}
                                          : std::string_view{};
        planned.cells[r][c] =
            detail::wrap_text(cell, widths[c] == 0 ? 1 : widths[c]);
        row_height = std::max(row_height, planned.cells[r][c].size());
      }
      planned.heights[r] = row_height;
    }

    std::size_t height = 0;
    for (const std::size_t h : planned.heights)
      height += h;
    if (_opts.borders) {
      height += _rows.size() + 1;
    } else if (_opts.header && _rows.size() > 1) {
      height += 1;
    }
    planned.height = height;
    return planned;
  }

  alignment _column_align(std::size_t col) const noexcept {
    return col < _columns.size() ? _columns[col].align : alignment::left;
  }

  std::string _justify(std::string_view cell, std::size_t width,
                       alignment where) const {
    const std::size_t seen = display_width(cell);
    const std::size_t free = width > seen ? width - seen : 0;
    std::size_t left = 0;
    if (where == alignment::center) {
      left = free / 2;
    } else if (where == alignment::right) {
      left = free;
    }
    return std::string(left, ' ') + std::string(cell) +
           std::string(free - left, ' ');
  }

  void _render_edge(std::ostream &out, color_profile profile, bool decorations,
                    const style &border, const layout &planned,
                    const table_glyphs &glyphs, std::string_view left,
                    std::string_view joint, std::string_view right) const {
    detail::write_with_style(out, border, left, profile, decorations);
    for (std::size_t c = 0; c < planned.widths.size(); ++c) {
      if (c > 0)
        detail::write_with_style(out, border, joint, profile, decorations);
      detail::write_with_style(
          out, border,
          detail::fill_with(glyphs.horizontal,
                            planned.widths[c] + 2 * _opts.cell_pad),
          profile, decorations);
    }
    detail::write_with_style(out, border, right, profile, decorations);
    out << '\n';
  }

  void _render_plain_underline(std::ostream &out, color_profile profile,
                               bool decorations, const style &border,
                               std::size_t width) const {
    detail::write_with_style(out, border, detail::fill_with("─", width),
                             profile, decorations);
    out << '\n';
  }

  void _render_row(std::ostream &out, const context &ctx, const style &border,
                   const layout &planned, std::size_t row,
                   const table_glyphs &glyphs) const {
    const bool headed = _opts.header && row == 0 &&
                        petal::detail::style_emits(
                            _opts.header_style, ctx.profile, ctx.decorations);
    const std::string pad(_opts.borders ? _opts.cell_pad : 0, ' ');
    const std::string_view gap = _opts.borders ? glyphs.vertical : "  ";

    for (std::size_t line = 0; line < planned.heights[row]; ++line) {
      if (_opts.borders)
        detail::write_with_style(out, border, glyphs.vertical, ctx.profile,
                                 ctx.decorations);
      for (std::size_t c = 0; c < planned.widths.size(); ++c) {
        if (c > 0)
          detail::write_with_style(out, border, gap, ctx.profile,
                                   ctx.decorations);
        const std::string_view cell =
            line < planned.cells[row][c].size()
                ? std::string_view{planned.cells[row][c][line]}
                : std::string_view{};
        const std::string justified =
            _justify(cell, planned.widths[c], _column_align(c));
        out << pad;
        if (headed)
          detail::write_with_style(out, _opts.header_style, justified,
                                   ctx.profile, ctx.decorations);
        else
          out << justified;
        out << pad;
      }
      if (_opts.borders)
        detail::write_with_style(out, border, glyphs.vertical, ctx.profile,
                                 ctx.decorations);
      out << '\n';
    }
  }

  std::vector<std::vector<std::string>> _rows;
  std::vector<column_options> _columns;
  table_options _opts;
};

inline table_node table(std::vector<std::vector<std::string>> rows,
                        std::vector<column_options> columns,
                        table_options opts = {}) {
  return table_node{std::move(rows), std::move(columns), std::move(opts)};
}

inline table_node table(std::vector<std::vector<std::string>> rows,
                        table_options opts = {}) {
  return table_node{std::move(rows), std::move(opts)};
}

// Glyph-set overloads: `table(rows, border_style::heavy)` selects the
// glyph set directly, overriding `opts.border`.
inline table_node table(std::vector<std::vector<std::string>> rows,
                        border_style which, table_options opts = {}) {
  opts.border = which;
  return table_node{std::move(rows), std::move(opts)};
}

inline table_node table(std::vector<std::vector<std::string>> rows,
                        std::vector<column_options> columns, border_style which,
                        table_options opts = {}) {
  opts.border = which;
  return table_node{std::move(rows), std::move(columns), std::move(opts)};
}

} // namespace petal::render
