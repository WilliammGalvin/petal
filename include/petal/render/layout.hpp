// SPDX-License-Identifier: MIT
#pragma once

// align<A> is compile-time (alignment is a template parameter); padding values
// are constexpr-constructible runtime data passed to pad().

#include <algorithm>
#include <cstddef>
#include <ostream>
#include <petal/render/core.hpp>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>

namespace petal::render {

template <alignment A, renderable Child> class aligned_node {
public:
  explicit aligned_node(Child child) : _child(std::move(child)) {}

  size measure(const context &ctx) const {
    const size child_size = _child.measure(ctx);
    return {ctx.width, child_size.height};
  }

  void render(const context &ctx, std::ostream &out) const {
    std::ostringstream buffer;
    _child.render(ctx, buffer);

    for (const std::string &line : detail::split_output(buffer.str())) {
      const std::size_t visible = display_width(line);
      const std::size_t free = ctx.width > visible ? ctx.width - visible : 0;

      std::size_t left = 0;
      std::size_t right = free;

      if constexpr (A == alignment::right) {
        left = free;
        right = 0;
      } else if constexpr (A == alignment::center) {
        left = free / 2;
        right = free - left;
      }

      out << std::string(left, ' ') << line << std::string(right, ' ') << '\n';
    }
  }

private:
  Child _child;
};

template <alignment A = alignment::left, renderable Child>
auto align(Child &&child) -> aligned_node<A, std::decay_t<Child>> {
  return aligned_node<A, std::decay_t<Child>>{std::forward<Child>(child)};
}

template <renderable Child> class padded_node {
public:
  padded_node(Child child, padding pad) : _child(std::move(child)), _pad(pad) {}

  size measure(const context &ctx) const {
    const std::size_t horizontal = _pad.left + _pad.right;
    const std::size_t inner_width =
        ctx.width > horizontal ? ctx.width - horizontal : 1;

    const context inner{inner_width, ctx.palette, ctx.profile, ctx.decorations};
    const size child_size = _child.measure(inner);
    const std::size_t width =
        std::min(ctx.width, child_size.width + horizontal);

    return {width, child_size.height + _pad.top + _pad.bottom};
  }

  void render(const context &ctx, std::ostream &out) const {
    const std::size_t horizontal = _pad.left + _pad.right;
    const std::size_t inner_width =
        ctx.width > horizontal ? ctx.width - horizontal : 1;
    const std::size_t block_width = measure(ctx).width;

    const context inner{inner_width, ctx.palette, ctx.profile, ctx.decorations};
    std::ostringstream buffer;
    _child.render(inner, buffer);

    for (std::size_t i = 0; i < _pad.top; ++i)
      out << '\n';

    for (const std::string &line : detail::split_output(buffer.str())) {
      out << std::string(_pad.left, ' ') << line;

      const std::size_t used = _pad.left + display_width(line);
      if (used < block_width)
        out << std::string(block_width - used, ' ');

      out << '\n';
    }

    for (std::size_t i = 0; i < _pad.bottom; ++i)
      out << '\n';
  }

private:
  Child _child;
  padding _pad;
};

template <renderable Child>
auto pad(Child &&child, padding p) -> padded_node<std::decay_t<Child>> {
  return padded_node<std::decay_t<Child>>{std::forward<Child>(child), p};
}

} // namespace petal::render
