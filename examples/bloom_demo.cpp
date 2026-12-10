// bloom_demo — a fictional garden planner showcasing petal's softer side:
// light theme, rounded boxes, gentle spacing, and friendly prompts.
//
// The CLI table is generated from bloom.cli.orchard; the generated header
// is checked in next to this file. Regenerate it with:
//   petal gen examples/bloom.cli.orchard -o examples/bloom.cli.hpp
// Everything is simulated gardening data kept in this file.

#include <iostream>
#include <string>
#include <string_view>
#include <vector>

#include <petal/output/print.hpp>
#include <petal/petal.hpp>
#include <petal/render.hpp>
#include <petal/ui/line_input.hpp>

#include "bloom.cli.hpp"

namespace bloom_cli {

using namespace petal;
namespace r = petal::render;

namespace {

const r::render_options kLight{.palette = &r::themes::light};

r::box_options rounded_box(std::string title) {
  r::box_options opts;
  opts.borders = r::border_style::rounded;
  opts.title = std::move(title);
  opts.title_align = r::alignment::center;
  opts.accent = style{.fg = color::green};
  opts.pad = r::padding{.left = 2, .right = 2, .top = 1, .bottom = 1};
  return opts;
}

auto kv(std::string_view label, std::string value) {
  std::string name{label};
  if (name.size() < 7)
    name.append(7 - name.size(), ' ');
  name += " :";
  return r::horizontal(
      r::spacing{1},
      r::text(name, style{.fg = color::green, .tm = text_modifier::bold}),
      r::text(std::move(value)));
}

} // namespace

int cmd_today(const command_context &) {
  r::draw(r::banner("BLOOM"), std::cout, kLight);
  std::cout << '\n';

  r::draw(r::box(r::vertical(kv("water", "tomatoes, basil, runner beans"),
                             kv("feed", "citrus x2 (half-strength)"),
                             kv("harvest", "courgettes are ready"),
                             kv("sow", "winter gem lettuce, before Friday")),
                 rounded_box("today in the garden")),
          std::cout, kLight);
  std::cout << '\n';

  r::table_options grid;
  grid.header = true;
  grid.borders = false;
  grid.header_style = style{.fg = color::green, .tm = text_modifier::bold};
  r::draw(r::table({{"BED", "NEXT WATERING", "FEED DUE"},
                    {"herbs", "today", "in 5 days"},
                    {"veg", "tomorrow", "today"},
                    {"pots", "today", "—"}},
                   grid),
          std::cout, kLight);
  return 0;
}

int cmd_add(const command_context &ctx) {
  const std::string_view plant = ctx.positionals().front();
  const std::string bed{ctx.value("bed").value_or("herbs")};
  const bool thirsty = ctx.flag("water");

  const std::string note = get_text_input("Anything to note? (optional)", "");

  r::draw(r::box(r::vertical(kv("planted", std::string(plant)), kv("bed", bed),
                             kv("water", thirsty ? "now" : "in a few days"),
                             kv("note", note.empty() ? "—" : note)),
                 rounded_box("new arrival")),
          std::cout, kLight);
  println("happy planting!",
          style{.fg = color::green, .tm = text_modifier::italic});
  return 0;
}

int cmd_beds_list(const command_context &) {
  r::table_options grid;
  grid.header = true;
  grid.borders = true;
  grid.border = r::border_style::rounded;
  grid.header_style = style{.fg = color::green, .tm = text_modifier::bold};
  grid.accent = style{.fg = color::green};

  r::draw(r::box(r::table({{"BED", "GROWING", "SUN"},
                           {"herbs", "basil, thyme, mint", "full"},
                           {"veg", "tomatoes, courgette, kale", "full"},
                           {"shade", "hostas, ferns", "dappled"},
                           {"pots", "citrus x2, olive", "full"}},
                          grid),
                 rounded_box("your beds")),
          std::cout, kLight);
  return 0;
}

int cmd_beds_water(const command_context &) {
  const std::vector<std::pair<std::string_view, bool>> beds{
      {"herbs", true}, {"veg", true}, {"pots", true}, {"shade", false}};

  auto row = [&](std::size_t i) {
    const auto &[name, done] = beds[i];
    return r::horizontal(
        r::spacing{1},
        r::text(done ? "●" : "○",
                style{.fg = done ? color::green : color::yellow,
                      .tm = text_modifier::bold}),
        r::text(std::string(name)),
        r::text(done ? "watered" : "still dry — tomorrow",
                style{.fg = color::default_fg, .tm = text_modifier::dim}));
  };
  r::draw(r::box(r::vertical(r::repeat(beds.size(), row),
                             r::progress_bar(3, 4, 22, "watering")),
                 rounded_box("watering round")),
          std::cout, kLight);
  return 0;
}

int cmd_journal(const command_context &ctx) {
  const bool this_week = ctx.flag("week");

  struct entry {
    std::string_view date;
    std::string_view text;
  };
  static constexpr std::array<entry, 3> entries{{
      {"Mon 2 Jun", "First courgette flowers. Bees everywhere "
                    "before breakfast — the squash bed is doing its job."},
      {"Wed 4 Jun", "Fed the citrus at half strength and finally "
                    "tied in the tomatoes. Basil repotted, much happier."},
      {"Fri 6 Jun", "Rain at last. Everything perked up; mint has "
                    "ideas about escaping its pot again."},
  }};

  std::vector<std::string> blocks;
  blocks.reserve(this_week ? entries.size() : entries.size() - 1);
  for (std::size_t i = this_week ? 0 : 1; i < entries.size(); ++i) {
    blocks.push_back(std::string(entries[i].date));
    blocks.push_back(std::string(entries[i].text));
  }
  auto render_block = [&](std::size_t i) {
    const bool is_date = i % 2 == 0;
    if (is_date)
      return r::text("— " + blocks[i] + " —",
                     style{.fg = color::green, .tm = text_modifier::bold});
    return r::text(blocks[i]);
  };
  r::draw(r::box(r::vertical(r::repeat(blocks.size(), render_block)),
                 rounded_box("garden journal")),
          std::cout, kLight);
  return 0;
}

} // namespace bloom_cli

static_assert(bloom_cli::app::find("now") == bloom_cli::app::find("today"));
static_assert(bloom_cli::app::find("beds") != nullptr);
static_assert(bloom_cli::app::version() == "0.9.3");

int main(int argc, char **argv) {
  return bloom_cli::run(argc, argv);
}
