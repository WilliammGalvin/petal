// SPDX-License-Identifier: MIT
#pragma once

// Platform seam for terminal operations.
//
// This header is the single place that declares how petal talks to the
// host terminal: size detection, TTY checks, virtual-terminal enablement,
// raw input mode, and single-byte console reads. Implementations live in
// src/platform/ (terminal_posix.cpp / terminal_windows.cpp); no other
// header may reach for OS terminal APIs directly.
//
// Stream mapping: the standard streams (std::cin/std::cout/std::cerr/
// std::clog) map to their OS handles. terminal_size() applied to any
// other stream reports the stdout terminal, preserving the historical
// width detection used for buffered output such as render_to_string().
// is_terminal() applied to any other stream returns false.

#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>

namespace petal::platform {

struct size {
  std::size_t width{};
  std::size_t height{};

  friend constexpr bool operator==(size, size) = default;
};

// Effective terminal size: COLUMNS/LINES environment variables first,
// then the OS terminal query (ioctl TIOCGWINSZ / console buffer info),
// then an 80x24 fallback. Widths below 20 columns are not honored and
// fall through to the next source, matching historical behavior.
[[nodiscard]] size terminal_size(const std::ostream &stream);

// Host platform family. Color detection is platform-aware (for example,
// an absent TERM means "no color" on POSIX but is the normal state of a
// Windows console), so the seam reports which family hosts the process.
enum class kind : std::uint8_t { posix, windows };

[[nodiscard]] kind host_kind() noexcept;

// Owning copy of an environment variable, or nullopt when unset. This
// is the seam's MSVC-safe replacement for std::getenv (deprecated as
// C4996 there): POSIX reads getenv directly, Windows uses _dupenv_s.
[[nodiscard]] std::optional<std::string>
environment_variable(std::string_view name);

// Whether `stream` is attached to a terminal (isatty / console mode).
[[nodiscard]] bool is_terminal(const std::ostream &stream);
[[nodiscard]] bool is_terminal(const std::istream &stream);

// Best-effort enablement of virtual-terminal processing on the stream's
// console. A no-op on POSIX; on Windows it attempts the modern flags and
// steps down gracefully when the host rejects them. Never called at
// static-initialization time; callers invoke it lazily.
void enable_virtual_terminal(const std::ostream &stream);
void enable_virtual_terminal(const std::istream &stream);

// RAII raw input mode for the console (stdin). While active, canonical
// line editing and echo are disabled. A nested raw_mode constructed
// while one is already active is inert; only the outermost guard
// restores the previous mode on destruction.
class raw_mode {
public:
  raw_mode();
  ~raw_mode();

  raw_mode(const raw_mode &) = delete;
  raw_mode &operator=(const raw_mode &) = delete;

private:
  bool _owner{false};
};

enum class byte_status {
  byte,        // read_byte stored one byte in its output parameter
  end_of_file, // input ended or an unrecoverable read error occurred
  retry,       // read was interrupted; no byte is available right now
};

// Polls console input for `timeout_ms` milliseconds (0 = immediate,
// negative = wait indefinitely until input is readable).
[[nodiscard]] bool byte_ready(int timeout_ms);

// Reads a single byte from console input without blocking semantics
// expectations beyond the underlying OS read: callers normally poll
// with byte_ready() first.
[[nodiscard]] byte_status read_byte(char &out);

} // namespace petal::platform
