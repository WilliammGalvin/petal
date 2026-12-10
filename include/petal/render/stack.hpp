// SPDX-License-Identifier: MIT
#pragma once

// Stack structure (vstack/hstack, child types) is compile-time; gap spacing is
// a constexpr-constructible runtime value: vertical(spacing{1}, ...) /
// horizontal(spacing{2}, ...).

#include <algorithm>
#include <cstddef>
#include <ostream>
#include <petal/render/core.hpp>
#include <sstream>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace petal::render {

template <renderable... Nodes> class vstack {
public:
  explicit vstack(std::tuple<Nodes...> nodes, std::size_t gap = 0)
      : _nodes(std::move(nodes)), _gap(gap) {}

  size measure(const context &ctx) const {
    std::size_t width = 0;
    std::size_t height = 0;
    std::size_t count = 0;

    std::apply(
        [&](const auto &...children) {
          const auto add = [&](const auto &child) {
            const size child_size = child.measure(ctx);
            width = std::max(width, child_size.width);
            height += child_size.height;
            ++count;
          };
          (add(children), ...);
        },
        _nodes);

    if (count > 1)
      height += _gap * (count - 1);

    return {width, height};
  }

  void render(const context &ctx, std::ostream &out) const {
    std::size_t index = 0;

    std::apply(
        [&](const auto &...children) {
          const auto emit = [&](const auto &child) {
            if (index++ > 0) {
              for (std::size_t i = 0; i < _gap; ++i)
                out << '\n';
            }
            child.render(ctx, out);
          };
          (emit(children), ...);
        },
        _nodes);
  }

private:
  std::tuple<Nodes...> _nodes;
  std::size_t _gap{0};
};

template <renderable... Nodes> class hstack {
public:
  explicit hstack(std::tuple<Nodes...> nodes, std::size_t gap = 0)
      : _nodes(std::move(nodes)), _gap(gap) {}

  size measure(const context &ctx) const {
    constexpr std::size_t count = sizeof...(Nodes);

    const std::vector<std::size_t> widths = _column_widths(ctx);
    std::size_t width = 0;
    for (const std::size_t column_width : widths)
      width += column_width;

    if constexpr (count > 1)
      width += _gap * (count - 1);

    std::size_t height = 0;
    std::size_t index = 0;

    std::apply(
        [&](const auto &...children) {
          const auto add = [&](const auto &child) {
            const context child_ctx{widths[index++], ctx.palette, ctx.profile,
                                    ctx.decorations};
            height = std::max(height, child.measure(child_ctx).height);
          };
          (add(children), ...);
        },
        _nodes);

    return {width, height};
  }

  void render(const context &ctx, std::ostream &out) const {
    const std::vector<std::size_t> widths = _column_widths(ctx);
    std::vector<std::vector<std::string>> cells;
    std::size_t max_height = 0;
    std::size_t index = 0;

    std::apply(
        [&](const auto &...children) {
          const auto add = [&](const auto &child) {
            const context child_ctx{widths[index++], ctx.palette, ctx.profile,
                                    ctx.decorations};
            std::ostringstream buffer;
            child.render(child_ctx, buffer);
            std::vector<std::string> lines = detail::split_output(buffer.str());
            max_height = std::max(max_height, lines.size());
            cells.push_back(std::move(lines));
          };
          (add(children), ...);
        },
        _nodes);

    for (std::size_t row = 0; row < max_height; ++row) {
      for (std::size_t column = 0; column < cells.size(); ++column) {
        const std::string_view line = row < cells[column].size()
                                          ? std::string_view{cells[column][row]}
                                          : std::string_view{};

        out << line;

        const std::size_t visible = display_width(line);
        if (widths[column] > visible)
          out << std::string(widths[column] - visible, ' ');

        if (column + 1 < cells.size())
          out << std::string(_gap, ' ');
      }
      out << '\n';
    }
  }

private:
  std::vector<std::size_t> _column_widths(const context &ctx) const {
    constexpr std::size_t count = sizeof...(Nodes);
    if constexpr (count == 0)
      return {};

    std::vector<std::size_t> preferred;
    preferred.reserve(count);
    std::size_t total = 0;

    std::apply(
        [&](const auto &...children) {
          const auto add = [&](const auto &child) {
            const size child_size = child.measure(ctx);
            const std::size_t width =
                std::max<std::size_t>(child_size.width, 1);
            preferred.push_back(width);
            total += width;
          };
          (add(children), ...);
        },
        _nodes);

    const std::size_t gaps = _gap * (count - 1);
    const std::size_t available = ctx.width > gaps ? ctx.width - gaps : count;

    if (total <= available)
      return preferred;

    std::vector<std::size_t> widths(count, 1);
    std::size_t budget = std::max(available, count);

    for (std::size_t i = 0; i < count; ++i) {
      if (i + 1 == count) {
        widths[i] = std::max<std::size_t>(budget, 1);
        break;
      }

      std::size_t width = (preferred[i] * available) / total;
      width = std::max<std::size_t>(width, 1);

      const std::size_t remaining = count - i - 1;
      const std::size_t cap = budget > remaining ? budget - remaining : 1;
      width = std::min(width, cap);

      widths[i] = width;
      budget -= width;
    }

    return widths;
  }

  std::tuple<Nodes...> _nodes;
  std::size_t _gap{0};
};

template <renderable... Nodes>
auto vertical(Nodes &&...nodes) -> vstack<std::decay_t<Nodes>...> {
  return vstack<std::decay_t<Nodes>...>{
      std::tuple<std::decay_t<Nodes>...>{std::forward<Nodes>(nodes)...}, 0};
}

template <renderable... Nodes>
auto vertical(spacing gap, Nodes &&...nodes) -> vstack<std::decay_t<Nodes>...> {
  return vstack<std::decay_t<Nodes>...>{
      std::tuple<std::decay_t<Nodes>...>{std::forward<Nodes>(nodes)...},
      gap.value};
}

template <renderable... Nodes>
auto horizontal(Nodes &&...nodes) -> hstack<std::decay_t<Nodes>...> {
  return hstack<std::decay_t<Nodes>...>{
      std::tuple<std::decay_t<Nodes>...>{std::forward<Nodes>(nodes)...}, 0};
}

template <renderable... Nodes>
auto horizontal(spacing gap, Nodes &&...nodes)
    -> hstack<std::decay_t<Nodes>...> {
  return hstack<std::decay_t<Nodes>...>{
      std::tuple<std::decay_t<Nodes>...>{std::forward<Nodes>(nodes)...},
      gap.value};
}

} // namespace petal::render
