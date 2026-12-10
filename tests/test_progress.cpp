#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <petal/render.hpp>
#include <sstream>
#include <string>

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

template <r::renderable Node>
std::string render(const Node &node, std::size_t width) {
  r::render_options opts;
  opts.width = width;
  return r::render_to_string(node, opts);
}

static_assert(r::renderable<r::progress_bar_node>);
static_assert(r::renderable<r::spinner_node>);

void test_progress_bar() {
  const r::context ctx{40, r::themes::plain};

  // Empty, partial, and full bars at an explicit width.
  CHECK(render(r::progress_bar(0, 10, 10), 40) == "░░░░░░░░░░ 0%\n");
  CHECK(render(r::progress_bar(5, 10, 10), 40) == "█████░░░░░ 50%\n");
  CHECK(render(r::progress_bar(10, 10, 10), 40) == "██████████ 100%\n");

  // Over-max clamps to full; negative and NaN read as empty.
  CHECK(render(r::progress_bar(15, 10, 10), 40) == "██████████ 100%\n");
  CHECK(render(r::progress_bar(-5, 10, 10), 40) == "░░░░░░░░░░ 0%\n");
  CHECK(
      render(r::progress_bar(std::numeric_limits<double>::quiet_NaN(), 10, 10),
             40) == "░░░░░░░░░░ 0%\n");

  // max == 0 (and negative max) is a safe empty bar, never a divide by zero.
  CHECK(render(r::progress_bar(5, 0, 10), 40) == "░░░░░░░░░░ 0%\n");
  CHECK(render(r::progress_bar(0, 0, 10), 40) == "░░░░░░░░░░ 0%\n");
  CHECK(render(r::progress_bar(5, -2, 10), 40) == "░░░░░░░░░░ 0%\n");

  // Optional label prefixes the bar.
  CHECK(render(r::progress_bar(2, 4, 8, "loading"), 40) ==
        "loading ████░░░░ 50%\n");
  r::progress_bar_options labeled;
  labeled.value = 1;
  labeled.max = 4;
  labeled.width = 8;
  labeled.label = "loading";
  CHECK(render(r::progress_bar(labeled), 40) == "loading ██░░░░░░ 25%\n");

  // Narrow widths round the filled count deterministically.
  CHECK(render(r::progress_bar(1, 2, 3), 40) == "██░ 50%\n");
  CHECK(render(r::progress_bar(0, 1, 1), 40) == "░ 0%\n");
  CHECK(render(r::progress_bar(1, 1, 1), 40) == "█ 100%\n");
  CHECK(render(r::progress_bar(1, 3, 2), 40) == "█░ 33%\n");

  // Width 0 fills the context width left by the percentage.
  CHECK(render(r::progress_bar(1, 2), 20) == "████████░░░░░░░░ 50%\n");
  CHECK(r::progress_bar(1, 2).measure(r::context{20, r::themes::plain}) ==
        r::size{20, 1});

  // An explicit width that overflows the context is clamped to fit it.
  CHECK(render(r::progress_bar(1, 2, 30), 20) == "████████░░░░░░░░ 50%\n");

  // measure() agrees with the rendered line width.
  CHECK(r::progress_bar(5, 10, 10).measure(ctx) == r::size{14, 1});
  CHECK(r::progress_bar(1, 4, 8, "loading").measure(ctx) == r::size{20, 1});

  // Custom single-column glyphs.
  r::progress_bar_options ascii;
  ascii.value = 3;
  ascii.max = 5;
  ascii.width = 5;
  ascii.filled = "#";
  ascii.track = "-";
  CHECK(render(r::progress_bar(ascii), 40) == "###-- 60%\n");

  // Empty glyphs fall back to the defaults instead of rendering nothing.
  r::progress_bar_options empty_glyphs = ascii;
  empty_glyphs.filled = "";
  empty_glyphs.track = "";
  CHECK(render(r::progress_bar(empty_glyphs), 40) == "███░░ 60%\n");

  // Palette_roles style the cells only under a color profile: the plain
  // (default) render above stays byte-exact.
  const std::string styled = r::render_to_string(
      r::progress_bar(5, 10, 10), {.width = 40,
                                   .palette = &r::themes::dark,
                                   .profile = color_profile::ansi16});
  CHECK(styled.find("\033[36m") != std::string::npos);
  CHECK(styled.find("\033[90m") != std::string::npos);
  CHECK(r::display_width(styled) == 14);
}

void test_spinner() {
  // Glyph sets are fixed tables; frame lookup wraps deterministically.
  CHECK(r::glyphs_for(r::spinner_style::braille).frames.size() == 10);
  CHECK(r::glyphs_for(r::spinner_style::ascii).frames.size() == 4);
  CHECK(r::spinner_frame(r::spinner_style::braille, 0) == "⠋");
  CHECK(r::spinner_frame(r::spinner_style::braille, 1) == "⠙");
  CHECK(r::spinner_frame(r::spinner_style::braille, 10) ==
        r::spinner_frame(r::spinner_style::braille, 0));
  CHECK(r::spinner_frame(r::spinner_style::ascii, 0) == "|");
  CHECK(r::spinner_frame(r::spinner_style::ascii, 1) == "/");
  CHECK(r::spinner_frame(r::spinner_style::ascii, 2) == "-");
  CHECK(r::spinner_frame(r::spinner_style::ascii, 3) == "\\");
  CHECK(r::spinner_frame(r::spinner_style::ascii, 4) == "|");

  // Deterministic: the same explicit frame always renders the same node.
  CHECK(render(r::spinner(r::spinner_options{.frame = 2}), 20) == "⠹\n");
  CHECK(render(r::spinner(2), 20) == "⠹\n");
  CHECK(render(r::spinner(12), 20) == render(r::spinner(2), 20));

  r::spinner_options working;
  working.set = r::spinner_style::ascii;
  working.frame = 1;
  working.label = "working";
  CHECK(render(r::spinner(working), 20) == "/ working\n");
  CHECK(r::spinner(working).measure(r::context{20, r::themes::plain}) ==
        r::size{9, 1});

  r::spinner_options braille_label;
  braille_label.frame = 0;
  braille_label.label = "go";
  CHECK(render(r::spinner(braille_label), 20) == "⠋ go\n");
  CHECK(r::spinner(braille_label).measure(r::context{20, r::themes::plain}) ==
        r::size{4, 1});
}

void test_live_region_degraded() {
  // A string stream is not a terminal: plain line-per-update output.
  std::ostringstream out;
  {
    r::live_region region(out);
    CHECK(!region.interactive());
    region.update("one");
    region.update("two");
    CHECK(out.str() == "one\ntwo\n");
    region.finish();
    CHECK(region.finished());
    CHECK(out.str() == "one\ntwo\n");
    region.finish();
    CHECK(out.str() == "one\ntwo\n");
  }
  CHECK(out.str() == "one\ntwo\n");

  // Explicitly non-interactive injection takes the same path.
  std::ostringstream injected;
  {
    r::live_region region(injected, false);
    region.update("a");
    region.finish();
    CHECK(injected.str() == "a\n");
  }

  // Options injection of `interactive` agrees with the bool constructor.
  std::ostringstream via_options;
  {
    r::live_region region(via_options,
                          r::live_region_options{.interactive = false});
    CHECK(!region.interactive());
    region.update("x");
    region.finish();
    CHECK(via_options.str() == "x\n");
  }

  // finish() with no updates writes nothing, in either scope lifetime.
  std::ostringstream empty;
  {
    r::live_region region(empty);
    region.finish();
    CHECK(empty.str().empty());
  }
  CHECK(empty.str().empty());

  // Leaving scope without finish() adds nothing in degraded mode: every
  // update was already terminated.
  std::ostringstream unterminated;
  {
    r::live_region region(unterminated);
    region.update("x");
  }
  CHECK(unterminated.str() == "x\n");
}

void test_live_region_interactive() {
  // Injected interactive mode exercises the rewrite path without a TTY:
  // hide cursor, write; move back, clear line, rewrite; terminate and
  // show the cursor on finish().
  std::ostringstream out;
  {
    r::live_region region(out, true);
    CHECK(region.interactive());
    region.update("one");
    CHECK(out.str() == "\033[?25lone");
    region.update("longer");
    CHECK(out.str() == "\033[?25lone\033[3D\033[2Klonger");
    region.finish();
    CHECK(out.str() == "\033[?25lone\033[3D\033[2Klonger\n\033[?25h");
    region.finish();
    CHECK(out.str() == "\033[?25lone\033[3D\033[2Klonger\n\033[?25h");
  }
  CHECK(out.str() == "\033[?25lone\033[3D\033[2Klonger\n\033[?25h");

  // A shorter replacement still rewrites from the previous line width.
  std::ostringstream shorter;
  {
    r::live_region region(shorter, true);
    region.update("longer");
    region.update("ab");
    region.finish();
    CHECK(shorter.str() == "\033[?25llonger\033[6D\033[2Kab\n\033[?25h");
  }

  // An empty first line needs no cursor-back on the next update.
  std::ostringstream empty_first;
  {
    r::live_region region(empty_first, true);
    region.update("");
    region.update("x");
    region.finish();
    CHECK(empty_first.str() == "\033[?25l\033[2Kx\n\033[?25h");
  }

  // The destructor finishes an unfinished region (restores the cursor).
  std::ostringstream scoped;
  {
    r::live_region region(scoped, true);
    region.update("working");
  }
  CHECK(scoped.str() == "\033[?25lworking\n\033[?25h");

  // finish() before any update emits nothing; a later update starts a
  // fresh line below it.
  std::ostringstream restarted;
  {
    r::live_region region(restarted, true);
    region.finish();
    CHECK(restarted.str().empty());
    region.update("again");
    region.finish();
    CHECK(restarted.str() == "\033[?25lagain\n\033[?25h");
  }
}

} // namespace

int main() {
  test_progress_bar();
  test_spinner();
  test_live_region_degraded();
  test_live_region_interactive();

  if (failures != 0) {
    std::cerr << failures << " check(s) failed\n";
    return EXIT_FAILURE;
  }

  std::cout << "progress tests passed\n";
  return EXIT_SUCCESS;
}
