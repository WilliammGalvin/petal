// SPDX-License-Identifier: MIT
#pragma once

#include <algorithm>
#include <array>
#include <cassert>
#include <charconv>
#include <cstddef>
#include <iostream>
#include <optional>
#include <petal/input/console_input.hpp>
#include <petal/output/ansi.hpp>
#include <petal/platform/terminal.hpp>
#include <petal/ui/dialog_input.hpp>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace petal {

struct default_label {
  template <typename U>
  constexpr std::string_view operator()(const U &value) const noexcept {
    return value;
  }
};

template <typename T, std::size_t N, typename ToString = default_label>
class multi_input {
  static_assert(N > 0, "petal: multi_input needs at least one choice");

public:
  constexpr multi_input(std::string_view message,
                        const std::array<T, N> &choices,
                        std::size_t starting_idx = 0, ToString to_str = {})
      : _message(message), _choices(choices), _to_str(std::move(to_str)),
        _index(starting_idx), _initial(_index.index()) {}

  // Injected-stream constructors (stage 4, spec §6.5): input is read from
  // `input` and the prompt is written to `output` instead of the standard
  // streams. The default constructor above keeps using std::cin/std::cout,
  // so existing call sites are unchanged.
  constexpr multi_input(std::string_view message,
                        const std::array<T, N> &choices,
                        std::size_t starting_idx, ToString to_str,
                        std::istream &input, std::ostream &output)
      : _message(message), _choices(choices), _to_str(std::move(to_str)),
        _index(starting_idx), _initial(_index.index()), _input(&input),
        _output(&output) {}

  constexpr multi_input(std::string_view message,
                        const std::array<T, N> &choices,
                        std::size_t starting_idx, std::istream &input,
                        std::ostream &output)
      : multi_input(message, choices, starting_idx, ToString{}, input, output) {
  }

  [[nodiscard]] std::size_t get_choice() {
    std::istream &in = _input_stream();
    std::ostream &out = _output_stream();

    // Input is not a real TTY stdin (an injected stream, a pipe, or a
    // file): read one line and parse it as a choice index. This replaces
    // the previous behavior of ignoring piped stdin and immediately
    // returning the starting index: piped/file input is now consumed,
    // with EOF, invalid text, and out-of-range indexes falling back to
    // the starting index.
    if (!platform::is_terminal(in)) {
      out << _message << " [";
      for (std::size_t i = 0; i < N; ++i) {
        if (i > 0)
          out << '/';
        out << _to_str(_choices[i]);
      }
      out << "] " << std::flush;

      std::string line;
      if (!std::getline(in, line)) {
        out << '\n';
        return _initial;
      }
      out << '\n';
      return _parse_index(line).value_or(_initial);
    }

    raw_mode guard;
    _draw();

    key k{};
    while (true) {
      if (!read_key(k)) {
        // read_key() peeks with byte_ready(0); block in the seam until
        // input is readable instead of sleep-polling. A false return
        // from the indefinite wait means the wait was interrupted
        // (e.g. EINTR), so retry. EOF still surfaces as a key::eof
        // event, which handle_key maps to cancel, as before.
        (void)platform::byte_ready(-1);
        continue;
      }

      switch (handle_key(_index, k)) {
      case dialog_action::redraw:
        _draw();
        break;

      case dialog_action::accept:
        out << '\n';
        return _index.index();

      case dialog_action::cancel:
        out << '\n';
        return _initial;

      case dialog_action::none:
        break;
      }
    }
  }

private:
  std::string_view _message;
  std::span<const T, N> _choices;
  [[no_unique_address]] ToString _to_str;
  dialog_index<N> _index;
  std::size_t _initial;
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

  // Parses a whole line (surrounding whitespace ignored) as a decimal
  // choice index; returns no value for empty, non-numeric, negative,
  // or out-of-range text.
  [[nodiscard]] std::optional<std::size_t>
  _parse_index(std::string_view raw) const {
    while (!raw.empty() &&
           (raw.front() == ' ' || raw.front() == '\t' || raw.front() == '\r'))
      raw.remove_prefix(1);
    while (!raw.empty() &&
           (raw.back() == ' ' || raw.back() == '\t' || raw.back() == '\r'))
      raw.remove_suffix(1);
    if (raw.empty())
      return std::nullopt;

    unsigned long long value = 0;
    const char *const first = raw.data();
    const char *const last = raw.data() + raw.size();
    const auto parsed = std::from_chars(first, last, value, 10);
    if (parsed.ec != std::errc{} || parsed.ptr != last || value >= N)
      return std::nullopt;
    return static_cast<std::size_t>(value);
  }

  void _draw() const {
    std::ostream &out = _output_stream();
    out << '\r' << ansi::clear_to_eol << _message << " [";
    for (std::size_t i = 0; i < N; ++i) {
      if (i > 0)
        out << '/';

      const bool is_selected = i == _index.index();
      out << (is_selected ? ansi::modifiers::bold : std::string_view{})
          << _to_str(_choices[i])
          << (is_selected ? ansi::reset : std::string_view{});
    }

    out << "]" << std::flush;
  }
};

} // namespace petal
