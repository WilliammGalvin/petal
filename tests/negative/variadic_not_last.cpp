// Must NOT compile: a variadic positional that is not last.
#include <array>
#include <petal/petal.hpp>
#include <string_view>

namespace {
int ok(const petal::command_context &) {
  return 0;
}
constexpr std::array<petal::positional, 2> pos{{
    {.name = "inputs", .variadic = true},
    {.name = "target"},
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
