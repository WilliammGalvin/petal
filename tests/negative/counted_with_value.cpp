// Must NOT compile: `counted` and `takes_value` are exclusive.
#include <array>
#include <petal/petal.hpp>
#include <string_view>

namespace {
int ok(const petal::command_context &) {
  return 0;
}
constexpr std::array<petal::option, 1> opts{{
    {.long_name = "v",
     .flags = petal::option_flag::counted | petal::option_flag::takes_value},
}};
constexpr std::array<petal::command, 1> cmds{{
    {.name = "go", .options = opts, .handler = &ok},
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
