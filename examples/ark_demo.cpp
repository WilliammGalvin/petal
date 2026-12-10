// ark_demo — a fictional backup tool showcasing petal's plain-text side:
// high-contrast theme, ascii borders and spinner, banner, confirmations.
//
// The CLI table is generated from ark.cli.orchard; the generated header
// is checked in next to this file. Regenerate it with:
//   petal gen examples/ark.cli.orchard -o examples/ark.cli.hpp
// Snapshots are simulated; no files are touched.

#include <array>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

#include <petal/output/print.hpp>
#include <petal/petal.hpp>
#include <petal/render.hpp>
#include <petal/ui/bool_input.hpp>

#include "ark.cli.hpp"

namespace ark_cli {

using namespace petal;
namespace r = petal::render;

namespace {

const r::render_options kContrast{.palette = &r::themes::high_contrast};

r::box_options ascii_box(std::string title) {
  r::box_options opts;
  opts.borders = r::border_style::ascii;
  opts.title = std::move(title);
  opts.title_align = r::alignment::left;
  opts.accent = style{.fg = color::white, .tm = text_modifier::bold};
  opts.pad = r::padding{.left = 1, .right = 1, .top = 0, .bottom = 0};
  return opts;
}

r::table_options ascii_table() {
  r::table_options opts;
  opts.header = true;
  opts.borders = true;
  opts.border = r::border_style::ascii;
  opts.header_style = style{.fg = color::white, .tm = text_modifier::bold};
  opts.accent = style{.fg = color::white};
  return opts;
}

} // namespace

int cmd_backup(const command_context &ctx) {
  const std::string dest{ctx.value("dest").value_or("nas")};
  const bool incremental = ctx.flag("incremental");

  r::draw(r::banner("ARK"), std::cout, kContrast);
  std::cout << '\n';

  auto step = [&](std::size_t i) {
    static constexpr std::array<std::string_view, 4> frames{
        "scanning working set...", "hashing blocks...", "writing snapshot ...",
        "verifying..."};
    if (i < 3)
      return r::text(std::string(frames[i]) +
                     (i == 0 && incremental ? " (incremental)" : ""));
    return r::text(std::string(frames[i]));
  };
  r::draw(r::box(r::vertical(r::repeat(4, step),
                             r::progress_bar({.value = 1842,
                                              .max = 1842,
                                              .width = 28,
                                              .label = "blocks",
                                              .filled = "#",
                                              .track = "-"}),
                             r::repeat(2,
                                       [](std::size_t f) {
                                         return r::spinner(
                                             {.set = r::spinner_style::ascii,
                                              .frame = f,
                                              .label = "checking parity"});
                                       })),
                 ascii_box("snapshot -> " + dest)),
          std::cout, kContrast);
  std::cout << '\n';

  r::draw(r::table({{"ITEM", "DETAIL"},
                    {"snapshot id", "b71d04"},
                    {"destination", dest},
                    {"blocks", "1,842 written, 0 errors"},
                    {"size", "3.9 GiB (1.1 GiB new)"},
                    {"duration", "42s"}},
                   ascii_table()),
          std::cout, kContrast);
  return 0;
}

int cmd_list(const command_context &) {
  r::draw(r::banner("ARK"), std::cout, kContrast);
  std::cout << '\n';
  r::draw(r::table({{"ID", "DATE", "SIZE", "LABEL"},
                    {"b71d04", "2026-06-07 09:12", "3.9 GiB", "pre-release"},
                    {"a3f9c1", "2026-06-05 22:40", "3.8 GiB", "nightly"},
                    {"77aa10", "2026-06-01 09:00", "3.7 GiB", "weekly"},
                    {"d204be", "2026-05-25 09:00", "3.6 GiB", "weekly"}},
                   ascii_table()),
          std::cout, kContrast);
  r::rule_options foot;
  foot.label = "4 snapshots · 15.0 GiB total";
  foot.label_align = r::alignment::right;
  r::draw(r::rule(foot), std::cout, kContrast);
  return 0;
}

int cmd_restore(const command_context &ctx) {
  const std::string_view id = ctx.positionals().front();

  bool go = ctx.flag("force");
  if (!go)
    go = get_bool_input("Restore snapshot " + std::string(id) +
                            " over the current files?",
                        false);
  if (!go) {
    r::draw(
        r::box(r::text("aborted - nothing was restored"), ascii_box("restore")),
        std::cout, kContrast);
    return 0;
  }

  r::draw(r::box(r::vertical(r::text("snapshot : " + std::string(id),
                                     style{.tm = text_modifier::bold}),
                             r::text("files    : 1,842 restored"),
                             r::text("skipped  : 0 (forced overwrite)"),
                             r::progress_bar({.value = 1842,
                                              .max = 1842,
                                              .width = 24,
                                              .label = "restore",
                                              .filled = "#",
                                              .track = "-"})),
                 ascii_box("restore complete")),
          std::cout, kContrast);
  return 0;
}

int cmd_verify(const command_context &) {
  r::draw(r::table({{"CHECK", "RESULT"},
                    {"sha256 manifest", "OK"},
                    {"block parity (2/2)", "OK"},
                    {"index rebuild", "OK"},
                    {"retention policy", "OK"},
                    {"destination reachable", "OK"}},
                   ascii_table()),
          std::cout, kContrast);
  r::draw(r::rule(), std::cout, kContrast);
  println("5/5 checks passed - snapshots are sound",
          style{.fg = color::green, .tm = text_modifier::bold});
  return 0;
}

} // namespace ark_cli

static_assert(ark_cli::app::find("snap") == ark_cli::app::find("backup"));
static_assert(ark_cli::app::find("ls") == ark_cli::app::find("list"));
static_assert(ark_cli::app::version() == "1.7.0");

int main(int argc, char **argv) {
  return ark_cli::run(argc, argv);
}
