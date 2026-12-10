// SPDX-License-Identifier: MIT
#pragma once

// text contents and style are runtime data; style itself is a
// constexpr-constructible value (see <petal/output/print.hpp>).

#include <algorithm>
#include <cstddef>
#include <ostream>
#include <petal/render/core.hpp>
#include <string>
#include <utility>
#include <vector>

namespace petal::render {

class text_node {
public:
  explicit text_node(std::string value) : _value(std::move(value)) {}

  text_node(std::string value, style s) : _value(std::move(value)), _style(s) {}

  size measure(const context &ctx) const {
    const std::vector<std::string> lines =
        detail::wrap_text(_value, detail::usable_width(ctx.width));

    std::size_t width = 0;
    for (const std::string &line : lines)
      width = std::max(width, display_width(line));

    return {width, lines.size()};
  }

  void render(const context &ctx, std::ostream &out) const {
    const std::vector<std::string> lines =
        detail::wrap_text(_value, detail::usable_width(ctx.width));
    const bool styled =
        petal::detail::style_emits(_style, ctx.profile, ctx.decorations);

    for (const std::string &line : lines) {
      if (styled) {
        petal::detail::write_style(out, _style, ctx.profile, ctx.decorations);
        out << line << ansi::reset;
      } else {
        out << line;
      }
      out << '\n';
    }
  }

private:
  std::string _value;
  style _style{};
};

inline text_node text(std::string value) {
  return text_node{std::move(value)};
}

inline text_node text(std::string value, style s) {
  return text_node{std::move(value), s};
}

} // namespace petal::render
