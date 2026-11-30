#include <cstddef>
#include <petal/input/command_parser.hpp>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace petal {
namespace {

constexpr std::size_t npos = static_cast<std::size_t>(-1);

std::size_t find_long(std::span<const option> options,
                      std::string_view name) noexcept {
  for (std::size_t i = 0; i < options.size(); ++i) {
    if (options[i].long_name == name)
      return i;
  }

  return npos;
}

std::size_t find_short(std::span<const option> options, char name) noexcept {
  if (name == '\0')
    return npos;

  for (std::size_t i = 0; i < options.size(); ++i) {
    if (options[i].short_name == name)
      return i;
  }

  return npos;
}

class parser {
public:
  parser(std::span<const std::string_view> args, const command &spec)
      : _args(args), _spec(spec), _states(spec.options.size()) {}

  parse_result run() {
    for (_index = 0; _index < _args.size(); ++_index) {
      const std::string_view token = _args[_index];

      if (_options_done) {
        _positionals.push_back(token);
        continue;
      }

      if (token == "--") {
        _options_done = true;
        continue;
      }

      if (token.size() > 1 && token.starts_with("--")) {
        if (!_parse_long(token))
          return _failure();
      } else if (token.size() > 1 && token[0] == '-' && token[1] != '-') {
        if (!_parse_short(token))
          return _failure();
      } else {
        _positionals.push_back(token);
      }
    }

    if (!_check_required_options() || !_check_positionals())
      return _failure();

    command_context context{_spec.options, std::move(_states),
                            std::move(_positionals), _args};

    parse_result result;
    result.context.emplace(std::move(context));
    return result;
  }

private:
  bool _parse_long(std::string_view token) {
    const std::string_view body = token.substr(2);
    const std::size_t equals = body.find('=');
    const bool has_inline = equals != std::string_view::npos;
    const std::string_view name = body.substr(0, equals);

    std::size_t index = find_long(_spec.options, name);
    bool negated = false;

    if (index == npos && name.starts_with("no-")) {
      const std::size_t candidate = find_long(_spec.options, name.substr(3));
      if (candidate != npos &&
          has_flag(_spec.options[candidate].flags, option_flag::negatable)) {
        index = candidate;
        negated = true;
      }
    }

    if (index == npos) {
      _error = parse_error_code::unknown_option;
      _message = "unknown option '" + std::string{token} + "'";
      return false;
    }

    const option &opt = _spec.options[index];

    if (has_flag(opt.flags, option_flag::takes_value)) {
      if (has_inline)
        return _set_value(index, body.substr(equals + 1), token);

      if (!_take_next_value())
        return false;

      return _set_value(index, _args[_index], token);
    }

    if (has_inline) {
      _error = parse_error_code::unexpected_value;
      _message = "option '--" + std::string{opt.long_name} +
                 "' does not take a value";
      return false;
    }

    return _set_flag(index, negated);
  }

  bool _parse_short(std::string_view token) {
    for (std::size_t pos = 1; pos < token.size(); ++pos) {
      const char name = token[pos];
      const std::size_t index = find_short(_spec.options, name);

      if (index == npos) {
        _error = parse_error_code::unknown_option;
        _message = "unknown option '-" + std::string(1, name) + "'";
        return false;
      }

      const option &opt = _spec.options[index];

      if (!has_flag(opt.flags, option_flag::takes_value)) {
        if (!_set_flag(index, false))
          return false;

        continue;
      }

      std::string_view rest = token.substr(pos + 1);
      if (!rest.empty() && rest.front() == '=') {
        rest.remove_prefix(1);
        return _set_value(index, rest, token);
      }

      if (!rest.empty())
        return _set_value(index, rest, token);

      if (!_take_next_value())
        return false;

      return _set_value(index, _args[_index], token);
    }

    return true;
  }

  bool _take_next_value() {
    if (_index + 1 >= _args.size() || _args[_index + 1] == "--") {
      _error = parse_error_code::missing_value;
      _message = "option '" + std::string{_args[_index]} + "' requires a value";
      return false;
    }

    ++_index;
    return true;
  }

  bool _set_value(std::size_t index, std::string_view value,
                  std::string_view spelling) {
    const option &opt = _spec.options[index];
    option_state &state = _states[index];

    if (state.seen && !has_flag(opt.flags, option_flag::repeatable)) {
      _error = parse_error_code::duplicate_option;
      _message = "option '" + std::string{spelling} +
                 "' was given more than once";
      return false;
    }

    state.seen = true;
    ++state.count;
    state.values.push_back(value);
    return true;
  }

  bool _set_flag(std::size_t index, bool negated) {
    const option &opt = _spec.options[index];
    option_state &state = _states[index];

    if (has_flag(opt.flags, option_flag::counted)) {
      state.seen = true;
      ++state.count;
      return true;
    }

    if (state.seen && !has_flag(opt.flags, option_flag::repeatable)) {
      _error = parse_error_code::duplicate_option;
      _message = "option '--" + std::string{opt.long_name} +
                 "' was given more than once";
      return false;
    }

    state.seen = true;
    state.negated = negated;
    ++state.count;
    return true;
  }

  bool _check_required_options() {
    for (std::size_t i = 0; i < _spec.options.size(); ++i) {
      if (has_flag(_spec.options[i].flags, option_flag::required) &&
          !_states[i].seen) {
        _error = parse_error_code::missing_required_option;
        _message = "missing required option '--" +
                   std::string{_spec.options[i].long_name} + "'";
        return false;
      }
    }

    return true;
  }

  bool _check_positionals() {
    if (_spec.positionals.empty())
      return true;

    std::size_t used = 0;
    for (const positional &spec : _spec.positionals) {
      if (spec.variadic) {
        if (spec.required && used >= _positionals.size()) {
          _error = parse_error_code::missing_required_positional;
          _message =
              "missing required argument '<" + std::string{spec.name} + ">'";
          return false;
        }

        used = _positionals.size();
        break;
      }

      if (used >= _positionals.size()) {
        if (spec.required) {
          _error = parse_error_code::missing_required_positional;
          _message =
              "missing required argument '<" + std::string{spec.name} + ">'";
          return false;
        }

        break;
      }

      ++used;
    }

    if (used < _positionals.size()) {
      _error = parse_error_code::too_many_positionals;
      _message = "unexpected argument '" +
                 std::string{_positionals[used]} + "'";
      return false;
    }

    return true;
  }

  parse_result _failure() const {
    parse_result result;
    result.code = _error;
    result.message = _message;
    return result;
  }

  std::span<const std::string_view> _args;
  const command &_spec;
  std::vector<option_state> _states;
  std::vector<std::string_view> _positionals;
  bool _options_done{false};
  std::size_t _index{0};
  parse_error_code _error{parse_error_code::none};
  std::string _message;
};

} // namespace

parse_result parse_command(std::span<const std::string_view> args,
                           const command &spec) {
  parser p{args, spec};
  return p.run();
}

} // namespace petal
