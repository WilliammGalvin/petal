#include <array>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <petal/input/args_parser.hpp>
#include <petal/output/print.hpp>
#include <petal/output/text.hpp>
#include <petal/petal.hpp>
#include <petal/ui/multi_input.hpp>
#include <sstream>
#include <string>
#include <string_view>
#include <unistd.h>
#include <utility>
#include <vector>

namespace {

int failures = 0;

#define CHECK(cond)                                                            \
  do {                                                                         \
    if (!(cond)) {                                                             \
      std::cerr << "FAIL " << __FILE__ << ':' << __LINE__ << ": " << #cond     \
                << '\n';                                                       \
      ++failures;                                                              \
    }                                                                          \
  } while (false)

struct argv_holder {
  std::vector<std::string> storage;
  std::vector<char *> argv;
};

argv_holder make_argv(std::initializer_list<std::string_view> args) {
  argv_holder holder;
  holder.storage.emplace_back("petal-tests");
  for (const std::string_view arg : args)
    holder.storage.emplace_back(arg);

  holder.argv.reserve(holder.storage.size());
  for (std::string &arg : holder.storage)
    holder.argv.push_back(arg.data());

  return holder;
}

void test_parser() {
  auto holder = make_argv({"run", "--verbose", "--out=file.txt", "-abc", "--",
                           "--not-a-flag", "-"});
  petal::args_parser parser{static_cast<int>(holder.argv.size()),
                            holder.argv.data()};

  CHECK(parser.program_name() == "petal-tests");
  CHECK(parser.raw_args().size() == 7);

  const auto &args = parser.args();
  CHECK(args.size() == 8);

  CHECK(args[0].type == petal::arg_type::positional);
  CHECK(args[0].content == "run");
  CHECK(!args[0].value.has_value());

  CHECK(args[1].type == petal::arg_type::long_flag);
  CHECK(args[1].content == "verbose");
  CHECK(!args[1].value.has_value());

  CHECK(args[2].type == petal::arg_type::long_flag);
  CHECK(args[2].content == "out");
  CHECK(args[2].value.has_value());
  CHECK(*args[2].value == "file.txt");

  CHECK(args[3].type == petal::arg_type::short_flag);
  CHECK(args[3].content == "a");
  CHECK(args[4].type == petal::arg_type::short_flag);
  CHECK(args[4].content == "b");
  CHECK(args[5].type == petal::arg_type::short_flag);
  CHECK(args[5].content == "c");

  CHECK(args[6].type == petal::arg_type::positional);
  CHECK(args[6].content == "--not-a-flag");

  CHECK(args[7].type == petal::arg_type::positional);
  CHECK(args[7].content == "-");

  auto inline_holder = make_argv({"-o=file"});
  petal::args_parser inline_parser{static_cast<int>(inline_holder.argv.size()),
                                   inline_holder.argv.data()};
  const auto &inline_args = inline_parser.args();
  CHECK(inline_args.size() == 1);
  CHECK(inline_args[0].type == petal::arg_type::short_flag);
  CHECK(inline_args[0].content == "o");
  CHECK(inline_args[0].value.has_value());
  CHECK(*inline_args[0].value == "file");
}

void test_style() {
  const auto bright = petal::fg("x", petal::color::red, true);
  CHECK(bright.st.fg == petal::color::red);
  CHECK(bright.st.bright_fg);
  CHECK(!bright.st.bright_bg);

  const auto combined =
      petal::with_text(petal::with_text("x", petal::text_modifier::bold),
                       petal::text_modifier::underline);
  CHECK(petal::has_flag(combined.st.tm, petal::text_modifier::bold));
  CHECK(petal::has_flag(combined.st.tm, petal::text_modifier::underline));

  const std::string codes = petal::to_string(combined.st.tm);
  CHECK(codes.find("\033[1m") != std::string::npos);
  CHECK(codes.find("\033[4m") != std::string::npos);
}

int handler_arg_count = -1;

int test_handler(petal::args_view args) {
  handler_arg_count = static_cast<int>(args.size());
  return 7;
}

struct test_config {
  static constexpr std::string_view name = "demo";
  static constexpr std::array<petal::command, 1> commands{{
      {.name = "go", .description = "Run it", .handler = &test_handler},
  }};
};

void test_cli() {
  using app = petal::cli<test_config>;

  [[maybe_unused]] petal::cli<> empty_app{};
  static_assert(petal::cli<>::command_count() == 0);

  std::ostringstream out;
  std::ostringstream err;

  std::vector<std::string_view> args{"go", "a", "b"};
  CHECK(app::dispatch(petal::args_view{args}, out, err) == 7);
  CHECK(handler_arg_count == 2);

  CHECK(app::find("go") != nullptr);
  CHECK(app::find("nope") == nullptr);

  std::vector<std::string_view> unknown{"nope"};
  CHECK(app::dispatch(petal::args_view{unknown}, out, err) == app::exit_usage);

  out.str({});
  out.clear();
  std::vector<std::string_view> help{"help"};
  CHECK(app::dispatch(petal::args_view{help}, out, err) == app::exit_ok);
  CHECK(out.str().find("go") != std::string::npos);
  CHECK(out.str().find("Run it") != std::string::npos);
}

void test_prompt_fallback() {
  const int saved_stdin = dup(STDIN_FILENO);
  CHECK(saved_stdin >= 0);
  CHECK(std::freopen("/dev/null", "r", stdin) != nullptr);

  static constexpr std::array<std::string_view, 3> choices{"a", "b", "c"};
  petal::multi_input prompt{"pick", choices, 2};
  CHECK(prompt.get_choice() == 2);

  if (saved_stdin >= 0) {
    dup2(saved_stdin, STDIN_FILENO);
    close(saved_stdin);
  }
}

} // namespace

int main() {
  test_parser();
  test_style();
  test_cli();
  test_prompt_fallback();

  if (failures != 0) {
    std::cerr << failures << " check(s) failed\n";
    return EXIT_FAILURE;
  }

  std::cout << "all tests passed\n";
  return EXIT_SUCCESS;
}
