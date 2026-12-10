// Must NOT compile: a required positional after an optional one.
#include <array>
#include <petal/petal.hpp>
#include <string_view>

namespace {
int ok(const petal::command_context &) {
  return 0;
}
constexpr std::array<petal::positional, 2> pos{{
    {.name = "input"},
    {.name = "target", .required = true},
}};
constexpr std::array<petal::command, 1> cmds{{
    {.name = "go", .positionals = pos, .handler = &ok},
}};
struct bad {
  static constexpr std::string_view name = "bad";
  static constexpr std::array<petal::command, 1> commands = cmds;
};
static_assert(petal::cli<bad>::command_count() == 1);
} // namespace
int main() {
  return 0;
}
