#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <petal/render.hpp>
#include <sstream>
#include <string>
#include <string_view>

namespace {

using namespace petal;
namespace r = petal::render;

int failures = 0;

#define CHECK(...)                                                             \
  do {                                                                         \
    if (!(__VA_ARGS__)) {                                                      \
      std::cerr << "FAIL " << __FILE__ << ':' << __LINE__ << ": "              \
                << #__VA_ARGS__ << '\n';                                       \
      ++failures;                                                              \
    }                                                                          \
  } while (false)

// Plain snapshots: render through a pinned fully-unstyled context so
// the checks do not depend on the ambient color environment (e.g.
// NO_COLOR deliberately keeps bold decorations, while CI runners merely
// happen to have it unset).
template <r::renderable Node>
std::string render(const Node &node, std::size_t width) {
  std::ostringstream out;
  node.render(r::context{width, r::themes::plain, color_profile::none,
                         false},
              out);
  return out.str();
}

struct divider {
  r::size measure(const r::context &ctx) const { return {ctx.width, 1}; }

  void render(const r::context &ctx, std::ostream &out) const {
    out << std::string(ctx.width, '-') << '\n';
  }
};

static_assert(r::renderable<divider>);
static_assert(r::renderable<r::text_node>);
static_assert(!r::renderable<int>);
static_assert(r::renderable_pack<r::text_node, divider>);
static_assert(r::themes::dark.heading.tm == text_modifier::bold);
static_assert(r::themes::plain.border.fg == color::default_fg);
static_assert(r::renderable<r::rule_node>);
static_assert(r::renderable<r::table_node>);
static_assert(r::renderable<r::banner_node>);
static_assert(r::renderable<r::boxed_node<r::text_node>>);
static_assert(r::themes::light.heading.tm == text_modifier::bold);
static_assert(r::themes::light.border.fg == color::black);
static_assert(r::themes::high_contrast.heading.tm == text_modifier::bold);
static_assert(r::themes::high_contrast.description.fg == color::bright_white);
// Themes are constexpr-customizable: any role can be overridden.
static constexpr r::theme custom_theme{
    r::themes::plain.border,
    style{.fg = color::red, .tm = text_modifier::underline},
    r::themes::plain.option, r::themes::plain.description,
    r::themes::plain.muted};
static_assert(custom_theme.heading.fg == color::red);
static_assert(r::themes::dark.option.fg == color::yellow);
static_assert(r::spacing{2}.value == 2);
static_assert(r::padding{.left = 1, .right = 1}.left == 1);
// align<A> is compile-time: alignment is a template parameter, so a
// mismatched policy fails to compile rather than misrendering at runtime.

void test_display_width() {
  CHECK(r::display_width("abc") == 3);
  CHECK(r::display_width("\033[31mred\033[0m") == 3);
  CHECK(r::display_width("\033[1;4mbold\033[0m") == 4);
  CHECK(r::display_width("é") == 1);
  CHECK(r::display_width("日本") == 4);
  CHECK(r::display_width("a\u0301") == 1);
  CHECK(r::display_width("\U0001F600") == 2);
}

void test_display_width_hardening() {
  // Grapheme-lite clusters count once.
  const std::string family = "\U0001F468\u200D\U0001F469\u200D\U0001F467";
  CHECK(r::display_width(family) == 2);
  CHECK(r::display_width("\U0001F469\u200D\U0001F4BB") == 2);
  const std::string flag = "\U0001F1FA\U0001F1F8";
  CHECK(r::display_width(flag) == 2);
  CHECK(r::display_width(flag + flag) == 4);
  CHECK(r::display_width("\U0001F44D\U0001F3FD") == 2);
  CHECK(r::display_width("\u2708\uFE0F") == 2);
  CHECK(r::display_width("\u2764\uFE0F") == 2);
  CHECK(r::display_width("a\u0301") == 1);

  // Clusters are never split by bytes_for_width.
  CHECK(r::detail::bytes_for_width(family, 2) == family.size());
  CHECK(r::detail::bytes_for_width(family, 1) == 0);
  CHECK(r::detail::bytes_for_width(flag, 2) == flag.size());
  CHECK(r::detail::bytes_for_width(flag, 1) == 0);

  // OSC (BEL- and ST-terminated), APC, and DCS sequences are skipped.
  CHECK(r::display_width(
            "\033]8;;https://example.com\033\\link\033]8;;\033\\") == 4);
  CHECK(r::display_width("\033]0;title\aabc") == 3);
  CHECK(r::display_width("\033_Gi=31;abcd\033\\xy") == 2);
  CHECK(r::display_width("\033Pz$rg\033\\ab") == 2);
  CHECK(r::display_width("ab\033]0;unterminated") == 2);
  const std::string linked = "\033]8;;u\033\\ab";
  CHECK(r::detail::bytes_for_width(linked, 2) == linked.size());
  CHECK(r::detail::bytes_for_width(linked, 1) == linked.size() - 1);

  // Tabs expand to the next multiple-of-8 column.
  CHECK(r::display_width("\t") == 8);
  CHECK(r::display_width("a\t") == 8);
  CHECK(r::display_width("abcdefg\t") == 8);
  CHECK(r::display_width("abcdefgh\t") == 16);
  CHECK(r::display_width("a\tb") == 9);
  CHECK(r::detail::bytes_for_width("a\tb", 8) == 2);
  CHECK(r::detail::bytes_for_width("a\tb", 9) == 3);
  CHECK(render(r::text("a\tb c"), 8) == "a\t\nb c\n");

  // Strict UTF-8: overlong, surrogate, out-of-range, and malformed
  // sequences decode to replacement characters. An invalid lead byte
  // (C0) is replaced per byte, matching the console decoder, while a
  // structurally complete sequence is validated as a unit.
  CHECK(r::display_width("\xC0\x80") == 2);
  CHECK(r::display_width("\xED\xA0\x80") == 1);
  CHECK(r::display_width("\xF4\x90\x80\x80") == 1);
  CHECK(r::display_width("\xC3\x28") == 2);
  CHECK(r::display_width("\xFF") == 1);

  // Wrapping hard-breaks between clusters, never inside one.
  CHECK(render(r::text(family + "x"), 2) == family + "\nx\n");
}

void test_text() {
  const r::context ctx{5, r::themes::plain};

  CHECK(r::text("hello world").measure(ctx) == r::size{5, 2});
  CHECK(render(r::text("hello world"), 5) == "hello\nworld\n");

  CHECK(render(r::text("a\nb"), 10) == "a\nb\n");
  CHECK(render(r::text(""), 10) == "\n");
  CHECK(render(r::text("a\n"), 10) == "a\n\n");
  CHECK(render(r::text("abcdefgh"), 3) == "abc\ndef\ngh\n");
  CHECK(render(r::text("abcdefgh"), 20) == "abcdefgh\n");
}

void test_vstack() {
  const r::context ctx{10, r::themes::plain};
  auto stack = r::vertical(r::text("a"), r::text("b"));

  CHECK(stack.measure(ctx) == r::size{1, 2});
  CHECK(render(stack, 10) == "a\nb\n");

  auto spaced = r::vertical(r::spacing{1}, r::text("a"), r::text("b"));
  CHECK(spaced.measure(ctx) == r::size{1, 3});
  CHECK(render(spaced, 10) == "a\n\nb\n");
}

void test_hstack() {
  const r::context wide{10, r::themes::plain};
  auto row = r::horizontal(r::text("ab"), r::text("cd"));

  CHECK(row.measure(wide) == r::size{4, 1});
  CHECK(render(row, 10) == "abcd\n");

  auto spaced = r::horizontal(r::spacing{1}, r::text("ab"), r::text("cd"));
  CHECK(spaced.measure(wide) == r::size{5, 1});
  CHECK(render(spaced, 10) == "ab cd\n");

  const r::context narrow{3, r::themes::plain};
  CHECK(row.measure(narrow) == r::size{3, 2});
  CHECK(render(row, 3) == "acd\nb  \n");
}

void test_align() {
  CHECK(render(r::align<r::alignment::left>(r::text("ab")), 5) == "ab   \n");
  CHECK(render(r::align<r::alignment::center>(r::text("ab")), 5) == " ab  \n");
  CHECK(render(r::align<r::alignment::right>(r::text("ab")), 5) == "   ab\n");
}

void test_padding() {
  const r::context ctx{10, r::themes::plain};
  auto padded = r::pad(
      r::text("x"), r::padding{.left = 1, .right = 1, .top = 1, .bottom = 1});

  CHECK(padded.measure(ctx) == r::size{3, 3});
  CHECK(render(padded, 10) == "\n x \n\n");
}

void test_repeat() {
  const r::context ctx{20, r::themes::plain};
  auto list = r::repeat(
      3, [](std::size_t i) { return r::text("item " + std::to_string(i)); });

  CHECK(list.measure(ctx) == r::size{6, 3});
  CHECK(render(list, 20) == "item 0\nitem 1\nitem 2\n");

  auto empty = r::repeat(0, [](std::size_t) { return r::text("x"); });
  CHECK(empty.measure(ctx) == r::size{0, 0});
  CHECK(render(empty, 20).empty());
}

void test_custom_node() {
  CHECK(render(divider{}, 4) == "----\n");

  auto document = r::vertical(r::text("title"), divider{});
  CHECK(render(document, 5) == "title\n-----\n");
}

void test_draw() {
  std::ostringstream out;
  r::draw(r::text("abc"), out, {.width = 2});
  CHECK(out.str() == "ab\nc\n");
}

void test_nested_styling() {
  // Styling rides on the context, so nested nodes keep their color even
  // though hstack/box render children through intermediate buffers.
  const r::context colorful{20, r::themes::plain, color_profile::ansi16, true};
  std::ostringstream out;
  r::horizontal(r::text("A"), r::text("B", style{.fg = color::red}))
      .render(colorful, out);
  CHECK(out.str().find("\033[31mB\033[0m") != std::string::npos);

  out.str({});
  r::box(r::text("hi", style{.fg = color::green})).render(colorful, out);
  CHECK(out.str().find("\033[32mhi\033[0m") != std::string::npos);

  // render_to_string() targets a string, so it stays plain by default.
  CHECK(
      render(r::horizontal(r::text("A"), r::text("B", style{.fg = color::red})),
             20) == "AB\n");

  // ...unless a profile is forced on.
  const std::string forced =
      r::render_to_string(r::text("hi", style{.fg = color::green}),
                          {.width = 20, .profile = color_profile::ansi16});
  CHECK(forced.find("\033[32mhi\033[0m") != std::string::npos);

  // ...or forced off.
  std::ostringstream plain_out;
  r::draw(r::text("hi", style{.fg = color::green}), plain_out,
          {.width = 20, .profile = color_profile::none});
  CHECK(plain_out.str() == "hi\n");
}

void test_box() {
  const r::context ctx{10, r::themes::plain};

  auto ascii = r::box<r::border_style::ascii>(r::text("hi"));
  CHECK(ascii.measure(ctx) == r::size{6, 3});
  CHECK(render(ascii, 10) == "+----+\n| hi |\n+----+\n");

  CHECK(render(r::box(r::text("hi")), 10) == "┌────┐\n│ hi │\n└────┘\n");
  CHECK(render(r::box<r::border_style::rounded>(r::text("hi")), 10) ==
        "╭────╮\n│ hi │\n╰────╯\n");
  CHECK(render(r::box<r::border_style::double_line>(r::text("hi")), 10) ==
        "╔════╗\n║ hi ║\n╚════╝\n");

  // A title widens the box to fit the " title " tag.
  r::box_options titled;
  titled.borders = r::border_style::single;
  titled.pad = r::padding{.left = 1, .right = 1, .top = 0, .bottom = 0};
  titled.title = "AB";
  titled.title_align = r::alignment::left;
  titled.accent = style{};
  CHECK(render(r::box(r::text("hi"), titled), 20) ==
        "┌─ AB ─┐\n│ hi   │\n└──────┘\n");

  // Padding adds blank bordered rows and wider content rows.
  r::box_options padded;
  padded.borders = r::border_style::ascii;
  padded.pad = r::padding{.left = 2, .right = 2, .top = 1, .bottom = 1};
  padded.title = "";
  padded.title_align = r::alignment::left;
  padded.accent = style{};
  auto padded_box = r::box(r::text("x"), padded);
  CHECK(padded_box.measure(ctx) == r::size{7, 5});
  CHECK(render(padded_box, 12) ==
        "+-----+\n|     |\n|  x  |\n|     |\n+-----+\n");

  // Content wraps to the available width; the box never exceeds it.
  auto wrapped = r::box(r::text("hello world"));
  CHECK(wrapped.measure(ctx) == r::size{9, 4});
  CHECK(render(wrapped, 10) == "┌───────┐\n│ hello │\n│ world │\n└───────┘\n");
}

void test_rule() {
  const r::context ctx{6, r::themes::plain};

  CHECK(r::rule().measure(ctx) == r::size{6, 1});
  CHECK(render(r::rule(), 6) == "──────\n");
  CHECK(render(r::rule("-"), 6) == "------\n");
  CHECK(render(r::hr(), 6) == "──────\n");

  r::rule_options labeled;
  labeled.fill = "─";
  labeled.label = "hi";
  labeled.label_align = r::alignment::center;
  labeled.accent = style{};
  labeled.width = 0;
  CHECK(r::rule(labeled).measure(r::context{10, r::themes::plain}) ==
        r::size{10, 1});
  CHECK(render(r::rule(labeled), 10) == "─── hi ───\n");

  r::rule_options left_labeled = labeled;
  left_labeled.label_align = r::alignment::left;
  CHECK(render(r::rule(left_labeled), 10) == " hi ──────\n");

  r::rule_options right_labeled = labeled;
  right_labeled.label_align = r::alignment::right;
  CHECK(render(r::rule(right_labeled), 10) == "────── hi \n");

  r::rule_options fixed = labeled;
  fixed.label = "";
  fixed.width = 4;
  CHECK(render(r::rule(fixed), 10) == "────\n");
}

void test_table() {
  const r::context ctx{20, r::themes::plain};

  r::table_options headed;
  headed.header = true;
  headed.borders = true;
  headed.header_style = style{.tm = text_modifier::bold};
  headed.accent = style{};
  headed.cell_pad = 1;
  auto grid = r::table({{"name", "age"}, {"ada", "36"}}, headed);
  CHECK(grid.measure(ctx) == r::size{14, 5});
  CHECK(render(grid, 20) == "┌──────┬─────┐\n"
                            "│ name │ age │\n"
                            "├──────┼─────┤\n"
                            "│ ada  │ 36  │\n"
                            "└──────┴─────┘\n");

  // Header styling is a no-op without color support, so the grid matches.
  auto plain_grid = r::table({{"name", "age"}, {"ada", "36"}});
  CHECK(render(plain_grid, 20) == render(grid, 20));

  // Per-column alignment.
  std::vector<r::column_options> cols{{r::alignment::right, 0},
                                      {r::alignment::left, 0}};
  r::table_options aligned_opts;
  aligned_opts.header = false;
  aligned_opts.borders = true;
  aligned_opts.header_style = style{.tm = text_modifier::bold};
  aligned_opts.accent = style{};
  aligned_opts.cell_pad = 1;
  auto aligned = r::table({{"aa", "b"}, {"c", "dd"}}, cols, aligned_opts);
  CHECK(render(aligned, 20) == "┌────┬────┐\n"
                               "│ aa │ b  │\n"
                               "├────┼────┤\n"
                               "│  c │ dd │\n"
                               "└────┴────┘\n");

  // Without borders, columns are separated by two spaces.
  r::table_options borderless;
  borderless.header = false;
  borderless.borders = false;
  borderless.header_style = style{.tm = text_modifier::bold};
  borderless.accent = style{};
  borderless.cell_pad = 1;
  auto flat = r::table({{"a", "b"}, {"c", "d"}}, borderless);
  CHECK(flat.measure(ctx) == r::size{4, 2});
  CHECK(render(flat, 20) == "a  b\nc  d\n");

  // Wide cells wrap so the table fits the width.
  auto narrow = r::table({{"hello world"}});
  const r::size narrow_size = narrow.measure(r::context{8, r::themes::plain});
  CHECK(narrow_size.width <= 8);
  CHECK(render(narrow, 8) == "┌──────┐\n"
                             "│ hell │\n"
                             "│ o    │\n"
                             "│ worl │\n"
                             "│ d    │\n"
                             "└──────┘\n");

  // Ragged rows pad missing cells; an empty table renders nothing.
  auto ragged = r::table({{"a", "b", "c"}, {"x"}});
  CHECK(ragged.measure(ctx) == r::size{13, 5});
  auto empty = r::table({});
  CHECK(empty.measure(ctx) == r::size{0, 0});
  CHECK(render(empty, 20).empty());
}

void test_table_glyph_sets() {
  // Glyph sets carry every junction a grid needs.
  CHECK(r::glyphs_for(r::border_style::single).cross == "┼");
  CHECK(r::glyphs_for(r::border_style::heavy).top_tee == "┳");
  CHECK(r::glyphs_for(r::border_style::heavy).left_tee == "┣");
  CHECK(r::glyphs_for(r::border_style::double_line).cross == "╬");
  CHECK(r::glyphs_for(r::border_style::ascii).right_tee == "+");
  CHECK(r::glyphs_for_table(r::border_style::heavy).bottom_right == "┛");

  const std::vector<std::vector<std::string>> rows{{"name", "age"},
                                                   {"ada", "36"}};
  const auto headed = [](r::border_style which) {
    r::table_options opts;
    opts.header = true;
    opts.borders = true;
    opts.border = which;
    return opts;
  };

  // Default single-line glyphs stay byte-identical to the historical grid.
  CHECK(render(r::table(rows, headed(r::border_style::single)), 20) ==
        "┌──────┬─────┐\n"
        "│ name │ age │\n"
        "├──────┼─────┤\n"
        "│ ada  │ 36  │\n"
        "└──────┴─────┘\n");
  CHECK(render(r::table(rows), 20) ==
        render(r::table(rows, headed(r::border_style::single)), 20));

  CHECK(render(r::table(rows, headed(r::border_style::heavy)), 20) ==
        "┏━━━━━━┳━━━━━┓\n"
        "┃ name ┃ age ┃\n"
        "┣━━━━━━╋━━━━━┫\n"
        "┃ ada  ┃ 36  ┃\n"
        "┗━━━━━━┻━━━━━┛\n");

  CHECK(render(r::table(rows, headed(r::border_style::double_line)), 20) ==
        "╔══════╦═════╗\n"
        "║ name ║ age ║\n"
        "╠══════╬═════╣\n"
        "║ ada  ║ 36  ║\n"
        "╚══════╩═════╝\n");

  CHECK(render(r::table(rows, headed(r::border_style::ascii)), 20) ==
        "+------+-----+\n"
        "| name | age |\n"
        "+------+-----+\n"
        "| ada  | 36  |\n"
        "+------+-----+\n");

  // Rounded corners have no rounded junctions, so tees stay single-line.
  CHECK(render(r::table(rows, headed(r::border_style::rounded)), 20) ==
        "╭──────┬─────╮\n"
        "│ name │ age │\n"
        "├──────┼─────┤\n"
        "│ ada  │ 36  │\n"
        "╰──────┴─────╯\n");

  // The border_style factory overload selects the same glyph set.
  r::table_options plain_headed;
  plain_headed.header = true;
  CHECK(render(r::table(rows, r::border_style::heavy, plain_headed), 20) ==
        render(r::table(rows, headed(r::border_style::heavy)), 20));

  // borders{false} fallback is unchanged by the glyph-set option.
  r::table_options borderless;
  borderless.borders = false;
  borderless.border = r::border_style::heavy;
  CHECK(render(r::table({{"a", "b"}, {"c", "d"}}, borderless), 20) ==
        "a  b\nc  d\n");

  // The extended glyph system also gives box a heavy variant; the
  // existing box styles are covered byte-for-byte in test_box().
  CHECK(render(r::box<r::border_style::heavy>(r::text("hi")), 10) ==
        "┏━━━━┓\n┃ hi ┃\n┗━━━━┛\n");
}

void test_banner() {
  const r::context ctx{20, r::themes::plain};

  CHECK(r::banner("I").measure(ctx) == r::size{5, 5});
  CHECK(render(r::banner("I"), 20) == "#####\n  #\n  #\n  #\n#####\n");

  // Lowercase maps to the same glyphs; unknown chars render blank.
  CHECK(render(r::banner("i"), 20) == render(r::banner("I"), 20));
  CHECK(r::banner("@").measure(ctx) == r::size{0, 5});
  CHECK(render(r::banner("@"), 20) == "\n\n\n\n\n");

  // Empty input renders nothing.
  CHECK(r::banner("").measure(ctx) == r::size{0, 0});
  CHECK(render(r::banner(""), 20).empty());

  // Words wrap at the context width: two 5-wide words need 5+3+5 columns.
  auto wrapped = r::banner("A B");
  CHECK(wrapped.measure(r::context{13, r::themes::plain}) == r::size{13, 5});
  const r::size split = wrapped.measure(r::context{11, r::themes::plain});
  CHECK(split == r::size{5, 10});
  CHECK(render(wrapped, 11) == " ###\n"
                               "#   #\n"
                               "#####\n"
                               "#   #\n"
                               "#   #\n"
                               "####\n"
                               "#   #\n"
                               "####\n"
                               "#   #\n"
                               "####\n");

  // Explicit newlines force line breaks.
  auto lines = r::banner("H\nI");
  CHECK(lines.measure(ctx) == r::size{5, 10});
}

} // namespace

int main() {
  test_display_width();
  test_display_width_hardening();
  test_text();
  test_vstack();
  test_hstack();
  test_align();
  test_padding();
  test_repeat();
  test_custom_node();
  test_draw();
  test_nested_styling();
  test_box();
  test_rule();
  test_table();
  test_table_glyph_sets();
  test_banner();

  if (failures != 0) {
    std::cerr << failures << " check(s) failed\n";
    return EXIT_FAILURE;
  }

  std::cout << "render tests passed\n";
  return EXIT_SUCCESS;
}
