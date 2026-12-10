// SPDX-License-Identifier: MIT
#pragma once

#include <cstddef>
#include <iostream>
#include <petal/input/console_input.hpp>
#include <petal/output/ansi.hpp>
#include <petal/platform/terminal.hpp>
#include <petal/render/core.hpp>
#include <string>
#include <string_view>
#include <utility>

namespace petal {

namespace detail {

// U+FFFD on invalid sequences, matching console_input's decoder.
inline void utf8_encode_one(std::string &out, char32_t cp) {
  if (cp < 0x80U) {
    out.push_back(static_cast<char>(cp));
  } else if (cp < 0x800U) {
    out.push_back(static_cast<char>(0xC0U | (cp >> 6)));
    out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
  } else if (cp < 0x10000U) {
    if (cp >= 0xD800U && cp <= 0xDFFFU)
      cp = 0xFFFDU;
    out.push_back(static_cast<char>(0xE0U | (cp >> 12)));
    out.push_back(static_cast<char>(0x80U | ((cp >> 6) & 0x3FU)));
    out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
  } else if (cp <= 0x10FFFFU) {
    out.push_back(static_cast<char>(0xF0U | (cp >> 18)));
    out.push_back(static_cast<char>(0x80U | ((cp >> 12) & 0x3FU)));
    out.push_back(static_cast<char>(0x80U | ((cp >> 6) & 0x3FU)));
    out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
  } else {
    out.append("\xEF\xBF\xBD");
  }
}

inline std::u32string utf8_decode(std::string_view in) {
  std::u32string out;
  for (std::size_t i = 0; i < in.size();) {
    const auto c = static_cast<unsigned char>(in[i]);
    if (c < 0x80U) {
      out.push_back(c);
      ++i;
      continue;
    }

    std::size_t len = 0;
    char32_t cp = 0;
    if (c >= 0xC2U && c <= 0xDFU && i + 1 < in.size()) {
      len = 2;
      cp = static_cast<char32_t>(c & 0x1FU);
    } else if (c >= 0xE0U && c <= 0xEFU && i + 2 < in.size()) {
      len = 3;
      cp = static_cast<char32_t>(c & 0x0FU);
    } else if (c >= 0xF0U && c <= 0xF4U && i + 3 < in.size()) {
      len = 4;
      cp = static_cast<char32_t>(c & 0x07U);
    }

    bool ok = len != 0;
    for (std::size_t k = 1; ok && k < len; ++k) {
      const auto u = static_cast<unsigned char>(in[i + k]);
      if ((u & 0xC0U) != 0x80U) {
        ok = false;
        break;
      }
      cp = (cp << 6) | static_cast<char32_t>(u & 0x3FU);
    }

    const char32_t shortest = len == 2 ? 0x80U : (len == 3 ? 0x800U : 0x10000U);
    if (!ok || cp < shortest || cp > 0x10FFFFU ||
        (cp >= 0xD800U && cp <= 0xDFFFU)) {
      out.push_back(0xFFFDU);
      ++i;
      continue;
    }

    out.push_back(cp);
    i += len;
  }
  return out;
}

inline std::string utf8_encode(const std::u32string &in) {
  std::string out;
  for (const char32_t cp : in)
    utf8_encode_one(out, cp);
  return out;
}

} // namespace detail

// Editable single-line buffer: text plus a code-point cursor. All operations
// are plain data manipulation (no terminal I/O), so they are unit-testable.
struct line_state {
  std::u32string text;
  std::size_t cursor{};

  void insert(char32_t ch) {
    text.insert(cursor, std::u32string::size_type{1}, ch);
    ++cursor;
  }

  bool erase_before() {
    if (cursor == 0)
      return false;
    text.erase(cursor - 1, std::u32string::size_type{1});
    --cursor;
    return true;
  }

  bool erase_at() {
    if (cursor >= text.size())
      return false;
    text.erase(cursor, std::u32string::size_type{1});
    return true;
  }

  bool move_left() {
    if (cursor == 0)
      return false;
    --cursor;
    return true;
  }

  bool move_right() {
    if (cursor >= text.size())
      return false;
    ++cursor;
    return true;
  }

  bool move_home() {
    if (cursor == 0)
      return false;
    cursor = 0;
    return true;
  }

  bool move_end() {
    if (cursor == text.size())
      return false;
    cursor = text.size();
    return true;
  }

  bool clear() {
    if (text.empty())
      return false;
    text.clear();
    cursor = 0;
    return true;
  }

  bool erase_word_before() {
    if (cursor == 0)
      return false;
    const std::size_t end = cursor;
    while (cursor > 0 &&
           (text[cursor - 1] == U' ' || text[cursor - 1] == U'\t'))
      --cursor;
    while (cursor > 0 && text[cursor - 1] != U' ' &&
           text[cursor - 1] != U'\t' && text[cursor - 1] != U'\n')
      --cursor;
    text.erase(cursor, end - cursor);
    return true;
  }
};

class line_input {
public:
  explicit line_input(std::string_view message,
                      std::string_view default_value = {})
      : _message(message), _initial(default_value),
        _state{detail::utf8_decode(default_value), 0} {
    _state.cursor = _state.text.size();
  }

  // Injected-stream constructor (stage 4, spec §6.5): input is read from
  // `input` and the prompt is written to `output` instead of the standard
  // streams. The default constructor above keeps using std::cin/std::cout,
  // so existing call sites are unchanged.
  line_input(std::string_view message, std::string_view default_value,
             std::istream &input, std::ostream &output)
      : _message(message), _initial(default_value),
        _state{detail::utf8_decode(default_value), 0}, _input(&input),
        _output(&output) {
    _state.cursor = _state.text.size();
  }

  line_input(std::string_view message, std::istream &input,
             std::ostream &output)
      : line_input(message, {}, input, output) {}

  [[nodiscard]] std::string get_line() {
    std::istream &in = _input_stream();
    std::ostream &out = _output_stream();

    // Input is not a real TTY stdin (an injected stream, a pipe, or a
    // file): read one line instead. This replaces the previous behavior
    // of ignoring piped stdin and immediately returning the default:
    // piped/file input is now consumed line-by-line, and only EOF before
    // any character yields the default (an empty line returns "").
    if (!platform::is_terminal(in)) {
      out << _message << ' ' << std::flush;
      std::string line;
      if (!std::getline(in, line)) {
        out << '\n';
        return _initial;
      }
      if (!line.empty() && line.back() == '\r')
        line.pop_back();
      out << '\n';
      return line;
    }

    raw_mode guard;
    _draw();

    key_event ev{};
    while (true) {
      if (!read_event(ev)) {
        // read_event() peeks with byte_ready(0); block in the seam until
        // input is readable instead of sleep-polling. A false return from
        // the indefinite wait means the wait was interrupted (e.g.
        // EINTR), so retry. EOF still surfaces as a key::eof event from
        // read_event(), and Esc semantics are unchanged.
        (void)platform::byte_ready(-1);
        continue;
      }

      switch (ev.k) {
      case key::enter:
        out << '\n';
        return detail::utf8_encode(_state.text);

      case key::escape:
      case key::eof:
        out << '\n';
        return _initial;

      case key::character:
        if (ev.ch >= 0x20U) {
          _state.insert(ev.ch);
          _draw();
        }
        break;

      case key::backspace:
        if (_state.erase_before())
          _draw();
        break;

      case key::del:
        if (_state.erase_at())
          _draw();
        break;

      case key::left:
        if (_state.move_left())
          _draw();
        break;

      case key::right:
        if (_state.move_right())
          _draw();
        break;

      case key::home:
        if (_state.move_home())
          _draw();
        break;

      case key::end:
        if (_state.move_end())
          _draw();
        break;

      case key::clear_line:
        if (_state.clear())
          _draw();
        break;

      case key::delete_word:
        if (_state.erase_word_before())
          _draw();
        break;

      default:
        break;
      }
    }
  }

private:
  std::string_view _message;
  std::string _initial;
  line_state _state;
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

  void _draw() const {
    std::ostream &out = _output_stream();
    const std::string shown = detail::utf8_encode(_state.text);
    out << '\r' << ansi::clear_to_eol << _message << ' ' << shown;
    const std::string after =
        detail::utf8_encode(_state.text.substr(_state.cursor));
    const std::size_t back = render::display_width(after);
    if (back > 0)
      out << ansi::cursor_back(back);
    out << std::flush;
  }
};

[[nodiscard]] inline std::string
get_text_input(std::string_view message, std::string_view default_value = {}) {
  line_input prompt{message, default_value};
  return prompt.get_line();
}

[[nodiscard]] inline std::string get_text_input(std::string_view message,
                                                std::string_view default_value,
                                                std::istream &input,
                                                std::ostream &output) {
  line_input prompt{message, default_value, input, output};
  return prompt.get_line();
}

[[nodiscard]] inline std::string get_text_input(std::string_view message,
                                                std::istream &input,
                                                std::ostream &output) {
  line_input prompt{message, input, output};
  return prompt.get_line();
}

} // namespace petal
