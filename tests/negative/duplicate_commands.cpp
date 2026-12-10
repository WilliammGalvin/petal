// Must NOT compile: two commands share the name "go".
#include <array>
#include <petal/petal.hpp>
#include <string_view>

namespace {
int ok(const petal::command_context &) {
  return 0;
}
constexpr std::array<petal::command, 2> cmds{{
    {.name = "go", .handler = &ok},
    {.name = "go", .handler = &ok},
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
