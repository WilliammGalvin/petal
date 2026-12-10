// Must NOT compile: negatable flags cannot take values.
#include <array>
#include <petal/petal.hpp>
#include <string_view>

namespace {
int ok(const petal::command_context &) {
  return 0;
}
constexpr std::array<petal::option, 1> opts{{
    {.long_name = "color",
     .flags = petal::option_flag::negatable | petal::option_flag::takes_value},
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
