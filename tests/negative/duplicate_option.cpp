// Must NOT compile: two options share the long name "value".
#include <array>
#include <petal/petal.hpp>
#include <string_view>

namespace {
int ok(const petal::command_context &) {
  return 0;
}
constexpr std::array<petal::option, 2> opts{{
    {.long_name = "value",
     .short_name = 'v',
     .flags = petal::option_flag::takes_value},
    {.long_name = "value",
     .short_name = 'w',
     .flags = petal::option_flag::takes_value},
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
