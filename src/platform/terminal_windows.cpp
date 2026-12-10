// SPDX-License-Identifier: MIT
#ifdef _WIN32
// Windows platform implementation.
//
// Built by the Windows CI job (stage 6, MSVC on windows-2025-vs2026);
// interactive raw-mode behavior on a real Windows console is still
// unverified. Every failure path degrades gracefully (plain-text
// output, default size, cooked input) instead of erroring.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <petal/platform/terminal.hpp>

#include <cstdlib>
#include <iostream>
#include <windows.h>

namespace petal::platform {
namespace {

// Parses an environment size variable; returns true when a value was
// present with at least `minimum` magnitude. Mirrors the POSIX rules.
bool env_size(const char *name, std::size_t minimum, std::size_t &value) {
  const std::optional<std::string> text = environment_variable(name);
  if (!text.has_value())
    return false;
  char *end = nullptr;
  const unsigned long parsed = std::strtoul(text->c_str(), &end, 10);
  if (end == text->c_str() || parsed < minimum)
    return false;
  value = static_cast<std::size_t>(parsed);
  return true;
}

HANDLE output_handle(const std::ostream &stream) {
  if (&stream == &std::cerr || &stream == &std::clog)
    return GetStdHandle(STD_ERROR_HANDLE);
  // std::cout and unrecognized streams report stdout, matching the
  // historical stdout-based width detection.
  return GetStdHandle(STD_OUTPUT_HANDLE);
}

bool close_enough_handle(HANDLE handle) {
  return handle != nullptr && handle != INVALID_HANDLE_VALUE;
}

// Attempts UTF-8 console output codepage exactly once per process;
// failure is tolerated (legacy codepages keep working as before).
void attempt_utf8_codepage_once() {
  static bool attempted = false;
  if (attempted)
    return;
  attempted = true;
  SetConsoleOutputCP(CP_UTF8);
}

struct raw_state {
  DWORD saved_mode{};
  bool saved_valid{false};
  bool active{false};
};

raw_state g_raw_state;

} // namespace

std::optional<std::string> environment_variable(std::string_view name) {
  const std::string key{name};
  char *buffer = nullptr;
  std::size_t length = 0;
  if (_dupenv_s(&buffer, &length, key.c_str()) != 0 || buffer == nullptr)
    return std::nullopt;
  std::string result{buffer};
  std::free(buffer);
  return result;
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
    CONSOLE_SCREEN_BUFFER_INFO info{};
    const HANDLE handle = output_handle(stream);
    if (close_enough_handle(handle) &&
        GetConsoleScreenBufferInfo(handle, &info) != 0 &&
        info.srWindow.Right >= info.srWindow.Left &&
        info.srWindow.Bottom >= info.srWindow.Top) {
      // srWindow is the visible terminal rectangle inside the buffer.
      const std::size_t columns = static_cast<std::size_t>(
          info.srWindow.Right - info.srWindow.Left + 1);
      const std::size_t rows = static_cast<std::size_t>(info.srWindow.Bottom -
                                                        info.srWindow.Top + 1);
      if (!have_columns && columns >= 20)
        result.width = columns;
      if (!have_lines && rows >= 1)
        result.height = rows;
    }
  }

  return result;
}

kind host_kind() noexcept {
  return kind::windows;
}

bool is_terminal(const std::ostream &stream) {
  if (&stream != &std::cout && &stream != &std::cerr && &stream != &std::clog)
    return false;
  DWORD mode = 0;
  const HANDLE handle = output_handle(stream);
  return close_enough_handle(handle) && GetConsoleMode(handle, &mode) != 0;
}

bool is_terminal(const std::istream &stream) {
  if (&stream != &std::cin)
    return false;
  DWORD mode = 0;
  const HANDLE handle = GetStdHandle(STD_INPUT_HANDLE);
  return close_enough_handle(handle) && GetConsoleMode(handle, &mode) != 0;
}

void enable_virtual_terminal(const std::ostream &stream) {
  attempt_utf8_codepage_once();

  const HANDLE handle = output_handle(stream);
  if (!close_enough_handle(handle))
    return;

  DWORD mode = 0;
  if (GetConsoleMode(handle, &mode) == 0)
    return;

  // Full request first; hosts without DISABLE_NEWLINE_AUTO_RETURN
  // reject it with ERROR_INVALID_PARAMETER, so step down to VT
  // processing alone, then give up silently on older consoles.
  const DWORD full =
      mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING | DISABLE_NEWLINE_AUTO_RETURN;
  if (SetConsoleMode(handle, full) != 0)
    return;
  SetConsoleMode(handle, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
}

void enable_virtual_terminal(const std::istream &stream) {
  if (&stream != &std::cin)
    return;

  attempt_utf8_codepage_once();

  const HANDLE handle = GetStdHandle(STD_INPUT_HANDLE);
  if (!close_enough_handle(handle))
    return;

  DWORD mode = 0;
  if (GetConsoleMode(handle, &mode) == 0)
    return;

  SetConsoleMode(handle, mode | ENABLE_VIRTUAL_TERMINAL_INPUT);
}

raw_mode::raw_mode() {
  raw_state &st = g_raw_state;
  if (st.active)
    return;

  const HANDLE handle = GetStdHandle(STD_INPUT_HANDLE);
  if (!close_enough_handle(handle))
    return;

  DWORD mode = 0;
  if (GetConsoleMode(handle, &mode) == 0)
    return;

  st.active = true;
  st.saved_mode = mode;
  st.saved_valid = true;

  // Clear line, echo, and processed input as one group so Ctrl+C and
  // other control keys arrive as input bytes, mirroring POSIX raw mode.
  // Virtual-terminal input rides along when the host accepts it; the
  // plain group clear is the fallback.
  const DWORD raw =
      mode & ~static_cast<DWORD>(ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT |
                                 ENABLE_PROCESSED_INPUT);
  if (SetConsoleMode(handle, raw | ENABLE_VIRTUAL_TERMINAL_INPUT) == 0 &&
      SetConsoleMode(handle, raw) == 0) {
    st.active = false;
    st.saved_valid = false;
    return;
  }

  _owner = true;
}

raw_mode::~raw_mode() {
  if (!_owner)
    return;

  const HANDLE handle = GetStdHandle(STD_INPUT_HANDLE);
  if (close_enough_handle(handle) && g_raw_state.saved_valid)
    SetConsoleMode(handle, g_raw_state.saved_mode);
  g_raw_state.active = false;
  g_raw_state.saved_valid = false;
}

bool byte_ready(int timeout_ms) {
  const HANDLE handle = GetStdHandle(STD_INPUT_HANDLE);
  if (!close_enough_handle(handle))
    return false;

  DWORD mode = 0;
  if (GetConsoleMode(handle, &mode) == 0)
    return true; // Redirected stdin: let the read itself decide.

  const DWORD wait = timeout_ms < 0 ? INFINITE : static_cast<DWORD>(timeout_ms);
  return WaitForSingleObject(handle, wait) == WAIT_OBJECT_0;
}

byte_status read_byte(char &out) {
  const HANDLE handle = GetStdHandle(STD_INPUT_HANDLE);
  if (!close_enough_handle(handle))
    return byte_status::end_of_file;

  DWORD consumed = 0;
  BOOL ok = FALSE;
  DWORD mode = 0;
  if (GetConsoleMode(handle, &mode) != 0)
    ok = ReadConsoleA(handle, &out, 1, &consumed, nullptr);
  else
    ok = ReadFile(handle, &out, 1, &consumed, nullptr);

  if (ok == 0 || consumed == 0)
    return byte_status::end_of_file;
  return byte_status::byte;
}

} // namespace petal::platform
#endif // _WIN32
