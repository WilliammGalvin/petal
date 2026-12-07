#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "sample.cli.hpp"

namespace {

int failures = 0;

#define CHECK(...)                                                             \
  do {                                                                         \
    if (!(__VA_ARGS__)) {                                                      \
      std::cerr << "FAIL " << __FILE__ << ':' << __LINE__ << ": "              \
                << #__VA_ARGS__ << '\n';                                       \
      ++failures;                                                              \
    }                                                                          \
  } while (false)

struct capture_state {
  bool shout{};
  std::string name;
  bool style{true};
  std::size_t who{};
};

capture_state capture;

} // namespace

int sample_cli::cmd_greet(const petal::command_context &ctx) {
  capture.shout = ctx.flag("shout");
  capture.name = std::string{ctx.value("name").value_or("")};
  capture.style = ctx.flag("style");
  capture.who = ctx.positionals().size();
  return 7;
}

int sample_cli::cmd_info(const petal::command_context &) { return 0; }

int sample_cli::cmd_container_ls(const petal::command_context &) { return 9; }

int main() {
  static_assert(sample_cli::app::command_count() == 3);
  static_assert(sample_cli::app::find("greet") != nullptr);
  static_assert(sample_cli::app::find("hi") == sample_cli::app::find("greet"));
  static_assert(sample_cli::app::find("info") != nullptr);
  static_assert(sample_cli::app::find("container") != nullptr);
  static_assert(sample_cli::app::find("c") == sample_cli::app::find("container"));
  static_assert(sample_cli::app::version() == "1.2.3");

  std::ostringstream out;
  std::ostringstream err;

  std::vector<std::string_view> args{"greet", "-s", "--name", "Ada", "one",
                                     "two"};
  CHECK(sample_cli::app::dispatch(args, out, err) == 7);
  CHECK(capture.shout);
  CHECK(capture.name == "Ada");
  CHECK(capture.style);
  CHECK(capture.who == 2);

  capture = {};
  out.str({});
  std::vector<std::string_view> no_style{"greet", "--no-style", "--name",
                                         "Bob"};
  CHECK(sample_cli::app::dispatch(no_style, out, err) == 7);
  CHECK(!capture.style);

  out.str({});
  std::vector<std::string_view> help{"help", "greet"};
  CHECK(sample_cli::app::dispatch(help, out, err) == 0);
  CHECK(out.str().find("Usage: sample greet") != std::string::npos);
  CHECK(out.str().find("--shout") != std::string::npos);

  out.str({});
  err.str({});
  std::vector<std::string_view> via_alias{"hi", "-s", "--name", "Ada"};
  CHECK(sample_cli::app::dispatch(via_alias, out, err) == 7);
  CHECK(capture.shout);

  capture = {};
  out.str({});
  err.str({});
  std::vector<std::string_view> clustered{"greet", "-sn", "Bob", "one"};
  CHECK(sample_cli::app::dispatch(clustered, out, err) == 7);
  CHECK(capture.shout);
  CHECK(capture.name == "Bob");
  CHECK(capture.who == 1);

  out.str({});
  err.str({});
  std::vector<std::string_view> nested{"container", "ls"};
  CHECK(sample_cli::app::dispatch(nested, out, err) == 9);

  out.str({});
  err.str({});
  std::vector<std::string_view> nested_alias{"c", "ls"};
  CHECK(sample_cli::app::dispatch(nested_alias, out, err) == 9);

  out.str({});
  std::vector<std::string_view> ver{"--version"};
  CHECK(sample_cli::app::dispatch(ver, out, err) == 0);
  CHECK(out.str() == "sample 1.2.3\n");

  err.str({});
  std::vector<std::string_view> bad{"greet", "--nope"};
  CHECK(sample_cli::app::dispatch(bad, out, err) ==
        sample_cli::app::exit_usage);
  CHECK(err.str().find("unknown option") != std::string::npos);

  if (failures != 0) {
    std::cerr << failures << " check(s) failed\n";
    return EXIT_FAILURE;
  }

  return EXIT_SUCCESS;
}
