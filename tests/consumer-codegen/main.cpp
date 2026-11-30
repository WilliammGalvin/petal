#include <iostream>
#include <string>

#include "consumer.cli.hpp"

namespace consumer {

int cmd_hello(const petal::command_context &ctx) {
  std::cout << "hello " << ctx.value("name").value_or("?") << '\n';
  return 0;
}

} // namespace consumer

int main(int argc, char **argv) { return consumer::run(argc, argv); }
