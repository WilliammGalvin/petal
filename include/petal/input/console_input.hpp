// SPDX-License-Identifier: MIT
#pragma once

#include <petal/platform/terminal.hpp>
#include <string>
#include <string_view>

namespace petal {

enum class key {
  up,
  down,
  left,
  right,
  enter,
  escape,
  other,
  eof,

  backspace,
  del,
  home,
  end,
  tab,
  shift_tab,
  page_up,
  page_down,
  clear_line,
  delete_word,
  character,
};

struct key_event {
  key k{key::other};
  char32_t ch{U'\0'};
};

// Raw terminal mode and byte-level console reads live behind the
// platform seam (petal/platform/terminal.hpp); the key decoders below
// and the public API here are unchanged.
class raw_mode {
public:
  raw_mode() = default;
  ~raw_mode() = default;

  raw_mode(const raw_mode &) = delete;
  raw_mode &operator=(const raw_mode &) = delete;

private:
  platform::raw_mode _guard;
};

static inline bool byte_ready(int ms) {
  return platform::byte_ready(ms);
}

namespace detail {

inline bool read_byte(char &out) {
  return platform::read_byte(out) == platform::byte_status::byte;
}

constexpr key csi_key(std::string_view params, char final_byte) noexcept {
  if (final_byte == '~') {
    if (params == "1" || params == "7")
      return key::home;

    if (params == "4" || params == "8")
      return key::end;

    if (params == "3")
      return key::del;

    if (params == "5")
      return key::page_up;

    if (params == "6")
      return key::page_down;

    return key::other;
  }

  if (!params.empty())
    return key::other;

  switch (final_byte) {
  case 'A':
    return key::up;
  case 'B':
    return key::down;
  case 'C':
    return key::right;
  case 'D':
    return key::left;
  case 'H':
    return key::home;
  case 'F':
    return key::end;
  case 'Z':
    return key::shift_tab;

  default:
    return key::other;
  }
}

inline key_event read_escape_event() {
  if (!byte_ready(20))
    return {key::escape};

  char intro{};
  if (!read_byte(intro))
    return {key::escape};

  if (intro != '[' && intro != 'O')
    return {key::other};

  std::string params;
  char c{};
  while (byte_ready(20) && read_byte(c)) {
    if (c >= '@' && c <= '~')
      return {csi_key(params, c)};

    if (params.size() < 16)
      params.push_back(c);
  }

  return {key::other};
}

inline key_event read_utf8(unsigned char lead) {
  int extra = 0;
  char32_t cp = 0;
  if (lead >= 0xC2U && lead <= 0xDFU) {
    extra = 1;
    cp = lead & 0x1FU;
  } else if (lead >= 0xE0U && lead <= 0xEFU) {
    extra = 2;
    cp = lead & 0x0FU;
  } else if (lead >= 0xF0U && lead <= 0xF4U) {
    extra = 3;
    cp = lead & 0x07U;
  } else {
    return {key::other};
  }

  for (int i = 0; i < extra; ++i) {
    char c{};
    if (!byte_ready(100) || !read_byte(c))
      return {key::other};

    const auto u = static_cast<unsigned char>(c);
    if ((u & 0xC0U) != 0x80U)
      return {key::other};

    cp = (cp << 6) | (u & 0x3FU);
  }

  const char32_t shortest =
      extra == 1 ? 0x80U : (extra == 2 ? 0x800U : 0x10000U);
  if (cp < shortest || cp > 0x10FFFFU || (cp >= 0xD800U && cp <= 0xDFFFU))
    return {key::other};

  return {key::character, cp};
}

inline key_event decode_byte(unsigned char b) {
  switch (b) {
  case '\n':
  case '\r':
    return {key::enter};

  case 0x7F:
  case 0x08:
    return {key::backspace};

  case '\t':
    return {key::tab};

  case 0x01:
    return {key::home};

  case 0x05:
    return {key::end};

  case 0x15:
    return {key::clear_line};

  case 0x17:
    return {key::delete_word};

  default:
    break;
  }

  if (b < 0x20U)
    return {key::other};

  if (b < 0x80U)
    return {key::character, b};

  return read_utf8(b);
}

} // namespace detail

inline bool read_event(key_event &out) {
  if (!byte_ready(0))
    return false;

  char c{};
  switch (platform::read_byte(c)) {
  case platform::byte_status::end_of_file:
    out = {key::eof};
    return true;
  case platform::byte_status::retry:
    return false;
  case platform::byte_status::byte:
    break;
  }

  out = (c == 27) ? detail::read_escape_event()
                  : detail::decode_byte(static_cast<unsigned char>(c));
  return true;
}

inline bool read_key(key &out) {
  key_event ev;
  if (!read_event(ev))
    return false;

  switch (ev.k) {
  case key::up:
  case key::down:
  case key::left:
  case key::right:
  case key::enter:
  case key::escape:
  case key::eof:
    out = ev.k;
    break;

  default:
    out = key::other;
    break;
  }

  return true;
}

} // namespace petal
