#pragma once

// Horizontal rule node: a full-width (or fixed-width) divider with an
// optional centered/left/right label.
//
// ```cpp
// namespace r = petal::render;
// r::draw(r::rule(), std::cout, {.width = 10});  // ──────────
// r::draw(r::rule({.label = "hi"}), std::cout, {.width = 10});
// // ─── hi ───
// ```

#include <cstddef>
#include <ostream>
#include <petal/render/core.hpp>
#include <string>
#include <utility>

namespace petal::render {

struct rule_options {
  // Repeated to fill the line; usually one display column wide ("─", "-").
  std::string fill{"─"};
  std::string label;
  alignment label_align{alignment::center};
  // Line color. Plain (the default) falls back to `context.palette.border`.
  style accent{};
  // 0 means "fill context.width".
  std::size_t width{0};
};

class rule_node {
public:
  explicit rule_node(rule_options opts) : _opts(std::move(opts)) {
    if (_opts.fill.empty())
      _opts.fill = "─";
  }

  size measure(const context &ctx) const { return {_line_width(ctx.width), 1}; }

  void render(const context &ctx, std::ostream &out) const {
    const style accent =
        _opts.accent.plain() ? ctx.palette.border : _opts.accent;
    const std::size_t width = _line_width(ctx.width);

    if (_opts.label.empty()) {
      detail::write_with_style(out, accent,
                               detail::fill_with(_opts.fill, width),
                               ctx.profile, ctx.decorations);
      out << '\n';
      return;
    }

    std::string tag = " " + _opts.label + " ";
    if (display_width(tag) > width && width > 0)
      tag.resize(detail::bytes_for_width(tag, width));
    const std::size_t tag_width = display_width(tag);
    const std::size_t free = width > tag_width ? width - tag_width : 0;

    std::size_t left = free / 2;
    if (_opts.label_align == alignment::left) {
      left = 0;
    } else if (_opts.label_align == alignment::right) {
      left = free;
    }
    const std::size_t right = free > left ? free - left : 0;

    detail::write_with_style(out, accent, detail::fill_with(_opts.fill, left),
                             ctx.profile, ctx.decorations);
    out << tag;
    detail::write_with_style(out, accent, detail::fill_with(_opts.fill, right),
                             ctx.profile, ctx.decorations);
    out << '\n';
  }

private:
  std::size_t _line_width(std::size_t outer) const noexcept {
    if (_opts.width == 0)
      return outer;
    return _opts.width < outer ? _opts.width : outer;
  }

  rule_options _opts;
};

inline rule_node rule(rule_options opts = {}) {
  return rule_node{std::move(opts)};
}

inline rule_node rule(std::string fill) {
  rule_options opts;
  opts.fill = std::move(fill);
  return rule_node{std::move(opts)};
}

// `hr` mirrors the HTML name; identical to `rule`.
inline rule_node hr(rule_options opts = {}) {
  return rule_node{std::move(opts)};
}

inline rule_node hr(std::string fill) {
  rule_options opts;
  opts.fill = std::move(fill);
  return rule_node{std::move(opts)};
}

} // namespace petal::render
