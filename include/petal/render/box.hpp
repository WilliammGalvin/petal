#pragma once

// Bordered container node: draws any `renderable` child inside a border
// with optional padding and an optional title embedded in the top edge.
//
// ```cpp
// using namespace petal;
// namespace r = petal::render;
// auto node = r::box<r::border_style::rounded>(
//     r::text("hello"), {.title = "greeting"});
// r::draw(node, std::cout, {.width = 20});
// // ╭─ greeting ─────╮
// // │ hello          │  (padded/trailing to fit)
// // ╰────────────────╯
// ```

#include <cstddef>
#include <cstdint>
#include <ostream>
#include <petal/render/core.hpp>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace petal::render {

enum class border_style : std::uint8_t {
  single,
  double_line,
  rounded,
  ascii,
  heavy
};

struct border_glyphs {
  std::string_view top_left;
  std::string_view top_right;
  std::string_view bottom_left;
  std::string_view bottom_right;
  std::string_view horizontal;
  std::string_view vertical;
  // Junction glyphs, used by grid tables (box corners/edges ignore them).
  // `rounded` keeps single-line junctions: there are no rounded tees.
  std::string_view top_tee;
  std::string_view bottom_tee;
  std::string_view left_tee;
  std::string_view right_tee;
  std::string_view cross;
};

inline constexpr border_glyphs glyphs_for(border_style which) noexcept {
  switch (which) {
  case border_style::double_line:
    return {"╔", "╗", "╚", "╝", "═", "║", "╦", "╩", "╠", "╣", "╬"};
  case border_style::rounded:
    return {"╭", "╮", "╰", "╯", "─", "│", "┬", "┴", "├", "┤", "┼"};
  case border_style::ascii:
    return {"+", "+", "+", "+", "-", "|", "+", "+", "+", "+", "+"};
  case border_style::heavy:
    return {"┏", "┓", "┗", "┛", "━", "┃", "┳", "┻", "┣", "┫", "╋"};
  case border_style::single:
  default:
    return {"┌", "┐", "└", "┘", "─", "│", "┬", "┴", "├", "┤", "┼"};
  }
}

struct box_options {
  border_style borders{border_style::single};
  padding pad{.left = 1, .right = 1};
  std::string title;
  alignment title_align{alignment::left};
  // Border color. Plain (the default) falls back to `context.palette.border`.
  style accent{};
};

template <renderable Child> class boxed_node {
public:
  boxed_node(Child child, box_options opts)
      : _child(std::move(child)), _opts(std::move(opts)) {}

  size measure(const context &ctx) const {
    const std::size_t inner = _inner_width(ctx.width);
    const context child_ctx{inner, ctx.palette, ctx.profile, ctx.decorations};
    const size child_size = _child.measure(child_ctx);
    const std::size_t content = std::max(child_size.width, _title_width());
    const std::size_t width =
        std::min(ctx.width, content + _horizontal_pad() + 2);
    return {width, child_size.height + _opts.pad.top + _opts.pad.bottom + 2};
  }

  void render(const context &ctx, std::ostream &out) const {
    const border_glyphs glyphs = glyphs_for(_opts.borders);
    const style border =
        _opts.accent.plain() ? ctx.palette.border : _opts.accent;

    const std::size_t inner = _inner_width(ctx.width);
    const context child_ctx{inner, ctx.palette, ctx.profile, ctx.decorations};
    std::ostringstream buffer;
    _child.render(child_ctx, buffer);
    std::vector<std::string> lines = detail::split_output(buffer.str());

    std::size_t content_width = _title_width();
    for (const std::string &line : lines)
      content_width = std::max(content_width, display_width(line));

    // The title can force the box wider than the child, but never wider
    // than the terminal: overlong titles are truncated on the top edge.
    const std::size_t room = ctx.width > 2 ? ctx.width - 2 : 1;
    const std::size_t inner_width =
        std::min(content_width + _opts.pad.left + _opts.pad.right, room);

    const auto edge = [&](std::string_view glyph) {
      detail::write_with_style(out, border, glyph, ctx.profile,
                               ctx.decorations);
    };
    const auto horizontal = [&](std::size_t count) {
      detail::write_with_style(out, border,
                               detail::fill_with(glyphs.horizontal, count),
                               ctx.profile, ctx.decorations);
    };

    // Top edge, with the title embedded when present.
    edge(glyphs.top_left);
    _render_title(out, glyphs, border, inner_width, ctx.profile,
                  ctx.decorations);
    edge(glyphs.top_right);
    out << '\n';

    for (std::size_t i = 0; i < _opts.pad.top; ++i)
      _render_blank(out, glyphs, border, inner_width, ctx.profile,
                    ctx.decorations);

    for (const std::string &line : lines)
      _render_content(out, glyphs, border, line, inner_width, ctx.profile,
                      ctx.decorations);

    for (std::size_t i = 0; i < _opts.pad.bottom; ++i)
      _render_blank(out, glyphs, border, inner_width, ctx.profile,
                    ctx.decorations);

    edge(glyphs.bottom_left);
    horizontal(inner_width);
    edge(glyphs.bottom_right);
    out << '\n';
  }

private:
  std::size_t _horizontal_pad() const noexcept {
    return _opts.pad.left + _opts.pad.right;
  }

  // Display width reserved for the " title " tag on the top edge.
  std::size_t _title_width() const {
    if (_opts.title.empty())
      return 0;
    return display_width(" " + _opts.title + " ");
  }

  std::size_t _inner_width(std::size_t outer) const noexcept {
    const std::size_t chrome = _horizontal_pad() + 2;
    return outer > chrome ? outer - chrome : 1;
  }

  void _render_title(std::ostream &out, const border_glyphs &glyphs,
                     const style &border, std::size_t inner_width,
                     color_profile profile, bool decorations) const {
    if (_opts.title.empty()) {
      detail::write_with_style(
          out, border, detail::fill_with(glyphs.horizontal, inner_width),
          profile, decorations);
      return;
    }

    std::string tag = " " + _opts.title + " ";
    if (display_width(tag) > inner_width && inner_width > 0) {
      tag.resize(detail::bytes_for_width(tag, inner_width));
    }
    const std::size_t tag_width = display_width(tag);
    const std::size_t free =
        inner_width > tag_width ? inner_width - tag_width : 0;

    std::size_t left = 1;
    if (_opts.title_align == alignment::center) {
      left = free / 2;
    } else if (_opts.title_align == alignment::right) {
      left = free;
    } else if (free == 0) {
      left = 0;
    } else {
      left = std::min<std::size_t>(1, free);
    }
    const std::size_t right = free > left ? free - left : 0;

    detail::write_with_style(out, border,
                             detail::fill_with(glyphs.horizontal, left),
                             profile, decorations);
    out << tag;
    detail::write_with_style(out, border,
                             detail::fill_with(glyphs.horizontal, right),
                             profile, decorations);
  }

  void _render_blank(std::ostream &out, const border_glyphs &glyphs,
                     const style &border, std::size_t inner_width,
                     color_profile profile, bool decorations) const {
    detail::write_with_style(out, border, glyphs.vertical, profile,
                             decorations);
    out << std::string(inner_width, ' ');
    detail::write_with_style(out, border, glyphs.vertical, profile,
                             decorations);
    out << '\n';
  }

  void _render_content(std::ostream &out, const border_glyphs &glyphs,
                       const style &border, std::string_view line,
                       std::size_t inner_width, color_profile profile,
                       bool decorations) const {
    const std::size_t chrome = _opts.pad.left + _opts.pad.right;
    const std::size_t area = inner_width > chrome ? inner_width - chrome : 0;
    const std::size_t seen = display_width(line);
    detail::write_with_style(out, border, glyphs.vertical, profile,
                             decorations);
    out << std::string(_opts.pad.left, ' ') << line
        << std::string(area > seen ? area - seen : 0, ' ')
        << std::string(_opts.pad.right, ' ');
    detail::write_with_style(out, border, glyphs.vertical, profile,
                             decorations);
    out << '\n';
  }

  Child _child;
  box_options _opts;
};

// Runtime border selection: honors `opts.borders`.
// Compile-time selection: `box<border_style::rounded>(child)` overrides
// `opts.borders` with `Style`.
template <renderable Child>
auto box(Child &&child, box_options opts = {})
    -> boxed_node<std::decay_t<Child>> {
  return boxed_node<std::decay_t<Child>>{std::forward<Child>(child),
                                         std::move(opts)};
}

template <border_style Style, renderable Child>
auto box(Child &&child, box_options opts = {})
    -> boxed_node<std::decay_t<Child>> {
  opts.borders = Style;
  return boxed_node<std::decay_t<Child>>{std::forward<Child>(child),
                                         std::move(opts)};
}

} // namespace petal::render
