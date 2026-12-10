// Must NOT compile: a branching command (with subcommands) that also
// declares positionals.
#include <array>
#include <petal/petal.hpp>
#include <string_view>

namespace {
int ok(const petal::command_context &) {
  return 0;
}
constexpr std::array<petal::command, 1> subs{{
    {.name = "ls", .handler = &ok},
}};
constexpr std::array<petal::positional, 1> pos{{
    {.name = "input", .required = true},
}};
constexpr std::array<petal::command, 1> cmds{{
    {.name = "container", .positionals = pos, .subcommands = subs},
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
