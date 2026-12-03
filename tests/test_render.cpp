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

template <r::renderable Node>
std::string render(const Node &node, std::size_t width) {
  return r::render_to_string(node, {.width = width});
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
  CHECK(r::display_width("日本") == 2);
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
  CHECK(render(r::align<r::alignment::center>(r::text("ab")), 5) ==
        " ab  \n");
  CHECK(render(r::align<r::alignment::right>(r::text("ab")), 5) ==
        "   ab\n");
}

void test_padding() {
  const r::context ctx{10, r::themes::plain};
  auto padded =
      r::pad(r::text("x"),
             r::padding{.left = 1, .right = 1, .top = 1, .bottom = 1});

  CHECK(padded.measure(ctx) == r::size{3, 3});
  CHECK(render(padded, 10) == "\n x \n\n");
}

void test_repeat() {
  const r::context ctx{20, r::themes::plain};
  auto list = r::repeat(3, [](std::size_t i) {
    return r::text("item " + std::to_string(i));
  });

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

} // namespace

int main() {
  test_display_width();
  test_text();
  test_vstack();
  test_hstack();
  test_align();
  test_padding();
  test_repeat();
  test_custom_node();
  test_draw();

  if (failures != 0) {
    std::cerr << failures << " check(s) failed\n";
    return EXIT_FAILURE;
  }

  std::cout << "render tests passed\n";
  return EXIT_SUCCESS;
}
