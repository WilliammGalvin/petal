// SPDX-License-Identifier: MIT
#ifndef _WIN32
#include <petal/platform/terminal.hpp>

#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <termios.h>
#include <unistd.h>

namespace petal::platform {
namespace {

int stream_fd(const std::ostream &stream) {
  if (&stream == &std::cout)
    return STDOUT_FILENO;
  if (&stream == &std::cerr || &stream == &std::clog)
    return STDERR_FILENO;
  // Unrecognized streams (e.g. render buffers) report stdout, matching
  // the historical stdout-based width detection.
  return STDOUT_FILENO;
}

// Parses an environment size variable; returns true when a value was
// present with at least `minimum` magnitude.
bool env_size(const char *name, std::size_t minimum,
              std::size_t &value) noexcept {
  const char *text = std::getenv(name);
  if (text == nullptr)
    return false;
  char *end = nullptr;
  const unsigned long parsed = std::strtoul(text, &end, 10);
  if (end == text || parsed < minimum)
    return false;
  value = static_cast<std::size_t>(parsed);
  return true;
}

struct raw_state {
  termios saved{};
  struct sigaction old_int{};
  struct sigaction old_term{};
  volatile std::sig_atomic_t active{0};
};

raw_state g_raw_state;

void restore_terminal_and_reraise(int sig) {
  if (g_raw_state.active)
    tcsetattr(STDIN_FILENO, TCSANOW, &g_raw_state.saved);
  std::raise(sig);
}

void install_signal_handlers() {
  struct sigaction sa{};
  sa.sa_handler = restore_terminal_and_reraise;
  sigemptyset(&sa.sa_mask);
  sa.sa_flags = static_cast<int>(SA_RESETHAND);
  sigaction(SIGINT, &sa, &g_raw_state.old_int);
  sigaction(SIGTERM, &sa, &g_raw_state.old_term);
}

void remove_signal_handlers() {
  sigaction(SIGINT, &g_raw_state.old_int, nullptr);
  sigaction(SIGTERM, &g_raw_state.old_term, nullptr);
}

} // namespace

std::optional<std::string> environment_variable(std::string_view name) {
  const std::string key{name};
  const char *value = std::getenv(key.c_str());
  if (value == nullptr)
    return std::nullopt;
  return std::string{value};
}

size terminal_size(const std::ostream &stream) {
  size result{80, 24};

  std::size_t env_value = 0;
  const bool have_columns = env_size("COLUMNS", 20, env_value);
  if (have_columns)
    result.width = env_value;
  const bool have_lines = env_size("LINES", 1, env_value);
  if (have_lines)
    result.height = env_value;

  if (!have_columns || !have_lines) {
    winsize queried{};
    if (ioctl(stream_fd(stream), TIOCGWINSZ, &queried) == 0) {
      if (!have_columns && queried.ws_col >= 20)
        result.width = queried.ws_col;
      if (!have_lines && queried.ws_row >= 1)
        result.height = queried.ws_row;
    }
  }

  return result;
}

kind host_kind() noexcept {
  return kind::posix;
}

bool is_terminal(const std::ostream &stream) {
  if (&stream == &std::cout)
    return isatty(STDOUT_FILENO) != 0;
  if (&stream == &std::cerr || &stream == &std::clog)
    return isatty(STDERR_FILENO) != 0;
  return false;
}

bool is_terminal(const std::istream &stream) {
  if (&stream == &std::cin)
    return isatty(STDIN_FILENO) != 0;
  return false;
}

void enable_virtual_terminal(const std::ostream &) {
}
void enable_virtual_terminal(const std::istream &) {
}

raw_mode::raw_mode() {
  raw_state &st = g_raw_state;
  if (st.active)
    return;

  if (!isatty(STDIN_FILENO) || tcgetattr(STDIN_FILENO, &st.saved) != 0)
    return;

  st.active = 1;
  install_signal_handlers();

  termios raw = st.saved;
  raw.c_lflag &= ~static_cast<tcflag_t>(ECHO | ICANON);
  if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) != 0) {
    remove_signal_handlers();
    st.active = 0;
    return;
  }

  _owner = true;
}

raw_mode::~raw_mode() {
  if (!_owner)
    return;

  tcsetattr(STDIN_FILENO, TCSAFLUSH, &g_raw_state.saved);
  remove_signal_handlers();
  g_raw_state.active = 0;
}

bool byte_ready(int timeout_ms) {
  fd_set fds;
  FD_ZERO(&fds);
  FD_SET(STDIN_FILENO, &fds);
  if (timeout_ms < 0) {
    // A null timeout blocks indefinitely (until readable or interrupted).
    return select(STDIN_FILENO + 1, &fds, nullptr, nullptr, nullptr) > 0;
  }
  timeval tv{timeout_ms / 1000, (timeout_ms % 1000) * 1000};
  return select(STDIN_FILENO + 1, &fds, nullptr, nullptr, &tv) > 0;
}

byte_status read_byte(char &out) {
  const ssize_t n = read(STDIN_FILENO, &out, 1);
  if (n == 1)
    return byte_status::byte;
  if (n < 0 && (errno == EINTR || errno == EAGAIN))
    return byte_status::retry;
  return byte_status::end_of_file;
}

} // namespace petal::platform
#endif // _WIN32
