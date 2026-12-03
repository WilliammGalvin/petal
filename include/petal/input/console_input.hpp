// SPDX-License-Identifier: MIT
#pragma once

#include <cerrno>
#include <csignal>
#include <string>
#include <string_view>
#include <sys/select.h>
#include <termios.h>
#include <unistd.h>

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

namespace detail {

struct raw_mode_state {
  termios saved{};
  volatile std::sig_atomic_t active{0};
};

inline raw_mode_state g_raw_state;

inline void restore_terminal_and_reraise(int sig) {
  if (g_raw_state.active)
    tcsetattr(STDIN_FILENO, TCSANOW, &g_raw_state.saved);

  raise(sig);
}

} // namespace detail

class raw_mode {
public:
  raw_mode() {
    auto &st = detail::g_raw_state;
    if (st.active)
      return;

    if (!isatty(STDIN_FILENO) || tcgetattr(STDIN_FILENO, &st.saved) != 0)
      return;

    st.active = 1;
    _install_handlers();

    termios raw = st.saved;
    raw.c_lflag &= ~static_cast<tcflag_t>(ECHO | ICANON);
    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) != 0) {
      _remove_handlers();
      st.active = 0;
      return;
    }

    _owner = true;
  }

  ~raw_mode() {
    if (!_owner)
      return;

    tcsetattr(STDIN_FILENO, TCSAFLUSH, &detail::g_raw_state.saved);
    _remove_handlers();
    detail::g_raw_state.active = 0;
  }

  raw_mode(const raw_mode &) = delete;
  raw_mode &operator=(const raw_mode &) = delete;

private:
  struct sigaction _old_int{};
  struct sigaction _old_term{};
  bool _owner{false};

  void _install_handlers() {
    struct sigaction sa{};
    sa.sa_handler = detail::restore_terminal_and_reraise;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = static_cast<int>(SA_RESETHAND);
    sigaction(SIGINT, &sa, &_old_int);
    sigaction(SIGTERM, &sa, &_old_term);
  }

  void _remove_handlers() {
    sigaction(SIGINT, &_old_int, nullptr);
    sigaction(SIGTERM, &_old_term, nullptr);
  }
};

static inline bool byte_ready(int ms) {
  fd_set fds;
  FD_ZERO(&fds);
  FD_SET(STDIN_FILENO, &fds);
  timeval tv{ms / 1000, (ms % 1000) * 1000};
  return select(STDIN_FILENO + 1, &fds, nullptr, nullptr, &tv) > 0;
}

namespace detail {

inline bool read_byte(char &out) { return read(STDIN_FILENO, &out, 1) == 1; }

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
  const ssize_t n = read(STDIN_FILENO, &c, 1);
  if (n == 0 || (n < 0 && errno != EINTR && errno != EAGAIN)) {
    out = {key::eof};
    return true;
  }

  if (n < 0)
    return false;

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
