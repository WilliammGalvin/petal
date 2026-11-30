#include <array>
#include <iostream>
#include <petal/petal.hpp>
#include <string_view>

namespace {

int hello(const petal::command_context &) {
  std::cout << "installed petal works\n";
  return 0;
}

constexpr std::array<petal::command, 1> app_commands{{
    {.name = "hello",
     .description = "Smoke-test the installed library",
     .handler = &hello},
}};

struct config {
  static constexpr std::string_view name = "consumer";
  static constexpr std::array<petal::command, 1> commands = app_commands;
};

} // namespace

int main(int argc, char **argv) {
  return petal::cli<config>::run(argc, argv);
}
