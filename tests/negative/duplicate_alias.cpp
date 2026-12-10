// Must NOT compile: an alias collides with a sibling command name.
#include <array>
#include <petal/petal.hpp>
#include <string_view>

namespace {
int ok(const petal::command_context &) {
  return 0;
}
constexpr std::array<std::string_view, 1> go_aliases{{"run"}};
constexpr std::array<petal::command, 2> cmds{{
    {.name = "go", .aliases = go_aliases, .handler = &ok},
    {.name = "run", .handler = &ok},
}};
struct bad {
  static constexpr std::string_view name = "bad";
  static constexpr std::array<petal::command, 2> commands = cmds;
};
static_assert(petal::cli<bad>::command_count() == 2);
} // namespace
int main() {
  return 0;
}
