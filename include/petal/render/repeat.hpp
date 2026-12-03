// SPDX-License-Identifier: MIT
#pragma once

// repeat(count, factory): count is a runtime value, factory must be deterministic and const-callable (measure() and render() both invoke it per index).


#include <algorithm>
#include <cstddef>
#include <ostream>
#include <petal/render/core.hpp>
#include <utility>

namespace petal::render {

template <typename F>
concept node_factory = requires(F make, std::size_t index) {
  requires renderable<decltype(make(index))>;
};

template <typename Make> class repeated_node {
public:
  repeated_node(std::size_t count, Make make)
      : _count(count), _make(std::move(make)) {}

  size measure(const context &ctx) const {
    std::size_t width = 0;
    std::size_t height = 0;

    for (std::size_t i = 0; i < _count; ++i) {
      const size child_size = _make(i).measure(ctx);
      width = std::max(width, child_size.width);
      height += child_size.height;
    }

    return {width, height};
  }

  void render(const context &ctx, std::ostream &out) const {
    for (std::size_t i = 0; i < _count; ++i)
      _make(i).render(ctx, out);
  }

private:
  std::size_t _count;
  Make _make;
};

template <typename Make>
  requires node_factory<Make>
auto repeat(std::size_t count, Make make)
    -> repeated_node<std::decay_t<Make>> {
  return repeated_node<std::decay_t<Make>>{count, std::move(make)};
}

} // namespace petal::render
