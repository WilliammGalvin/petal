// SPDX-License-Identifier: MIT
#pragma once

#include <array>
#include <cstddef>
#include <iostream>
#include <optional>
#include <petal/platform/terminal.hpp>
#include <petal/ui/multi_input.hpp>
#include <string>
#include <string_view>

namespace petal {

// Yes/no prompt (stage 4, spec §6.5). On a real TTY stdin it delegates to
// multi_input's raw-mode arrow-key interaction over {"yes", "no"}, exactly
// as get_bool_input always has; on any other input stream it reads one
// line and parses it instead (see get_bool()).
class bool_input {
public:
  explicit bool_input(std::string_view message, bool default_value = false)
      : _message(message), _default(default_value) {}

  // Injected-stream constructor: input is read from `input` and the
  // prompt is written to `output` instead of the standard streams.
  bool_input(std::string_view message, bool default_value, std::istream &input,
             std::ostream &output)
      : _message(message), _default(default_value), _input(&input),
        _output(&output) {}

  bool_input(std::string_view message, std::istream &input,
             std::ostream &output)
      : bool_input(message, false, input, output) {}

  [[nodiscard]] bool get_bool() {
    std::istream &in = _input_stream();
    std::ostream &out = _output_stream();

    // Input is not a real TTY stdin (an injected stream, a pipe, or a
    // file): read one line and parse y/yes/1 or n/no/0,
    // case-insensitively. This replaces the previous behavior of
    // ignoring piped stdin and immediately returning the default:
    // piped/file input is now consumed, with EOF and unrecognized text
    // falling back to the default. (The numeric forms are accepted in
    // the line-based path only; the TTY path never had text parsing.)
    if (!platform::is_terminal(in)) {
      out << _message << " [yes/no] " << std::flush;
      std::string line;
      if (!std::getline(in, line)) {
        out << '\n';
        return _default;
      }
      out << '\n';
      return _parse(line).value_or(_default);
    }

    static constexpr std::array<std::string_view, 2> options{"yes", "no"};
    multi_input prompt{_message, options,
                       _default ? std::size_t{0} : std::size_t{1}, in, out};
    return prompt.get_choice() == 0;
  }

  [[nodiscard]] bool get() { return get_bool(); }

private:
  std::string_view _message;
  bool _default;
  // Null means "use the standard stream", keeping the default
  // constructors free of non-constant stream references.
  std::istream *_input{nullptr};
  std::ostream *_output{nullptr};

  [[nodiscard]] std::istream &_input_stream() const {
    return _input != nullptr ? *_input : std::cin;
  }

  [[nodiscard]] std::ostream &_output_stream() const {
    return _output != nullptr ? *_output : std::cout;
  }

  // Trims surrounding whitespace and lowercases ASCII letters, then
  // maps y/yes/1 to true and n/no/0 to false; anything else (including
  // an empty line) has no value.
  [[nodiscard]] static std::optional<bool> _parse(std::string_view raw) {
    while (!raw.empty() &&
           (raw.front() == ' ' || raw.front() == '\t' || raw.front() == '\r'))
      raw.remove_prefix(1);
    while (!raw.empty() &&
           (raw.back() == ' ' || raw.back() == '\t' || raw.back() == '\r'))
      raw.remove_suffix(1);

    std::string folded;
    folded.reserve(raw.size());
    for (const char ch : raw) {
      const auto c = static_cast<unsigned char>(ch);
      folded.push_back(static_cast<char>(
          c >= 'A' && c <= 'Z' ? c - static_cast<unsigned char>('A') +
                                     static_cast<unsigned char>('a')
                               : c));
    }

    if (folded == "y" || folded == "yes" || folded == "1")
      return true;
    if (folded == "n" || folded == "no" || folded == "0")
      return false;
    return std::nullopt;
  }
};

[[nodiscard]] inline bool get_bool_input(std::string_view message,
                                         bool default_value = false) {
  bool_input prompt{message, default_value};
  return prompt.get_bool();
}

[[nodiscard]] inline bool get_bool_input(std::string_view message,
                                         bool default_value,
                                         std::istream &input,
                                         std::ostream &output) {
  bool_input prompt{message, default_value, input, output};
  return prompt.get_bool();
}

[[nodiscard]] inline bool get_bool_input(std::string_view message,
                                         std::istream &input,
                                         std::ostream &output) {
  bool_input prompt{message, input, output};
  return prompt.get_bool();
}

} // namespace petal
