#include <cstddef>
#include <petal/input/args_parser.hpp>
#include <string_view>

namespace petal {

void args_parser::_parse_args() {
  bool options_done = false;

  for (std::size_t i = 0; i < _raw_args.size(); ++i) {
    const std::string_view raw_arg = _raw_args[i];

    if (options_done) {
      _args.push_back({.type = arg_type::positional, .content = raw_arg});
      continue;
    }

    if (raw_arg == "--") {
      options_done = true;
      continue;
    }

    if (raw_arg.size() > 1 && raw_arg.front() == '-' &&
        raw_arg[1] != '-') {
      // Short form: "-o", "-abc" (combined flags), or "-o=value".
      if (raw_arg.size() > 2 && raw_arg[2] == '=') {
        _args.push_back({.type = arg_type::short_flag,
                         .content = raw_arg.substr(1, 1),
                         .value = raw_arg.substr(3)});
        continue;
      }

      for (std::size_t pos = 1; pos < raw_arg.size(); ++pos) {
        _args.push_back({.type = arg_type::short_flag,
                         .content = raw_arg.substr(pos, 1)});
      }
      continue;
    }

    if (raw_arg.size() > 2 && raw_arg.starts_with("--")) {
      // Long form: "--name" or "--name=value".
      const std::string_view body = raw_arg.substr(2);
      const std::size_t equals = body.find('=');

      if (equals == std::string_view::npos) {
        _args.push_back({.type = arg_type::long_flag, .content = body});
      } else {
        _args.push_back({.type = arg_type::long_flag,
                         .content = body.substr(0, equals),
                         .value = body.substr(equals + 1)});
      }
      continue;
    }

    // A lone "-" is treated as a positional (conventional stdin marker).
    _args.push_back({.type = arg_type::positional, .content = raw_arg});
  }
}

} // namespace petal
