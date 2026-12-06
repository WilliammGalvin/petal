// Showcases the petal render nodes: banner, box, rule, table, text styles,
// stacks, alignment, padding, and repetition across the built-in themes.
#include <iostream>
#include <petal/render.hpp>
#include <string>

namespace {

using namespace petal;
namespace r = petal::render;

void show(const char *label, const r::theme &palette) {
  std::cout << "--- " << label << " ---\n";
  const r::render_options opts{.width = 48, .palette = &palette};

  r::draw(r::banner("PETAL"), std::cout, opts);
  r::draw(r::rule(), std::cout, opts);
  {
    r::rule_options sep;
    sep.fill = "-";
    sep.label = "nodes";
    sep.label_align = r::alignment::center;
    sep.accent = style{};
    sep.width = 0;
    r::draw(r::rule(sep), std::cout, opts);
  }

  r::table_options status;
  status.header = true;
  status.borders = true;
  status.header_style = style{.tm = text_modifier::bold};
  status.accent = style{};
  status.cell_pad = 1;
  r::draw(r::table({{"node", "role"}, {"text", "words"}, {"box", "frame"}},
                   status),
          std::cout, opts);

  r::box_options framed;
  framed.borders = r::border_style::single;
  framed.pad = r::padding{.left = 1, .right = 1, .top = 0, .bottom = 0};
  framed.title = "boxed";
  framed.title_align = r::alignment::left;
  framed.accent = style{};
  r::draw(r::box(r::vertical(
                     r::text("plain, dark, light, high-contrast themes",
                             style{.tm = text_modifier::bold}),
                     r::text("fg/bg, bright, and modifiers via style")),
                 framed),
          std::cout, opts);
  r::draw(r::horizontal(r::spacing{2}, r::text("left"),
                        r::text("right", style{.tm = text_modifier::bold})),
          std::cout, opts);
  r::draw(r::repeat(3,
                    [](std::size_t i) {
                      return r::text("item " + std::to_string(i));
                    }),
          std::cout, opts);
  r::draw(r::align<r::alignment::center>(
              r::text("centered", style{.tm = text_modifier::bold})),
          std::cout, opts);
}

} // namespace

int main() {
  show("plain", r::themes::plain);
  show("dark", r::themes::dark);
  show("light", r::themes::light);
  show("high_contrast", r::themes::high_contrast);
  return 0;
}
