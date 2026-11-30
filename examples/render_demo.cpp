#include <cstddef>
#include <iostream>
#include <petal/render.hpp>
#include <string>

namespace {

using namespace petal;
namespace r = petal::render;

struct divider {
  r::size measure(const r::context &ctx) const { return {ctx.width, 1}; }

  void render(const r::context &ctx, std::ostream &out) const {
    out << std::string(ctx.width, '-') << '\n';
  }
};

} // namespace

int main() {
  const auto document = r::vertical(
      r::spacing{1},
      r::text("petal", style{.fg = color::magenta, .tm = text_modifier::bold}),
      divider{},
      r::horizontal(r::spacing{1}, r::text("status:"),
                    r::text("ok", style{.fg = color::green})),
      r::align<r::alignment::right>(
          r::text("v0.1.0", style{.fg = color::black, .bright_fg = true})),
      r::repeat(3, [](std::size_t i) {
        return r::horizontal(r::spacing{1}, r::text("item"),
                             r::text(std::to_string(i)));
      }));

  r::draw(document);
  return 0;
}
