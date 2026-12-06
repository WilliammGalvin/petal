// SPDX-License-Identifier: MIT
#pragma once

#include <chrono>
#include <cstddef>
#include <iostream>
#include <petal/input/console_input.hpp>
#include <petal/output/ansi.hpp>
#include <petal/render/core.hpp>
#include <string>
#include <string_view>
#include <thread>
#include <unistd.h>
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

    const char32_t shortest =
        len == 2 ? 0x80U : (len == 3 ? 0x800U : 0x10000U);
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

  [[nodiscard]] std::string get_line() {
    if (!isatty(STDIN_FILENO))
      return _initial;

    raw_mode guard;
    _draw();

    key_event ev{};
    while (true) {
      if (!read_event(ev)) {
        std::this_thread::sleep_for(
            std::chrono::milliseconds(key_failed_fetch_delay_ms));
        continue;
      }

      switch (ev.k) {
      case key::enter:
        std::cout << '\n';
        return detail::utf8_encode(_state.text);

      case key::escape:
      case key::eof:
        std::cout << '\n';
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
  static constexpr std::size_t key_failed_fetch_delay_ms = 10;

  std::string_view _message;
  std::string _initial;
  line_state _state;

  void _draw() const {
    const std::string shown = detail::utf8_encode(_state.text);
    std::cout << '\r' << ansi::clear_to_eol << _message << ' ' << shown;
    const std::string after =
        detail::utf8_encode(_state.text.substr(_state.cursor));
    const std::size_t back = render::display_width(after);
    if (back > 0)
      std::cout << ansi::cursor_back(back);
    std::cout << std::flush;
  }
};

[[nodiscard]] inline std::string
get_text_input(std::string_view message,
               std::string_view default_value = {}) {
  line_input prompt{message, default_value};
  return prompt.get_line();
}

} // namespace petal
