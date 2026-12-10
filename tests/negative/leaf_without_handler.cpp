// Must NOT compile: a leaf command without a handler.
#include <array>
#include <petal/petal.hpp>
#include <string_view>

namespace {
constexpr std::array<petal::command, 1> cmds{{
    {.name = "go"},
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
