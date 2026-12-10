// SPDX-License-Identifier: MIT
#pragma once

// Progress and live-output nodes.
//
// `progress_bar` and `spinner` are ordinary renderable nodes: their
// output is a pure function of their options and the render context, so
// rendering is deterministic and exact-string testable. In particular
// the spinner takes an explicit frame index; there is no clock in the
// render path (callers advance the frame from their own timer).
//
// `live_region` is the stateful counterpart for streams: it rewrites a
// single line in place on a terminal, and degrades to plain
// line-per-update output on non-terminal streams.
//
// ```cpp
// namespace r = petal::render;
// r::draw(r::progress_bar(3, 4, 12, "loading"), std::cout, {.width = 40});
// // loading █████████░░░ 75%
// r::draw(r::spinner({.frame = 2, .label = "working"}), std::cout);
// // ⠹ working
// r::live_region region(std::cout);
// region.update("step 1");
// region.update("step 2");
// region.finish();
// ```

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ostream>
#include <petal/output/ansi.hpp>
#include <petal/platform/terminal.hpp>
#include <petal/render/core.hpp>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace petal::render {

// --- progress_bar -------------------------------------------------------

struct progress_bar_options {
  double value{0};
  double max{1};
  // Bar cells. 0 fills the width left by the label and percentage in the
  // context; an explicit width is clamped to fit the context the same way.
  std::size_t width{0};
  std::string label{};
  // Single-column cell glyphs (empty falls back to the defaults).
  std::string filled{"█"};
  std::string track{"░"};
  // Plain styles fall back to the palette: heading for the filled cells,
  // muted for the track.
  style filled_style{};
  style track_style{};
};

class progress_bar_node {
public:
  explicit progress_bar_node(progress_bar_options opts)
      : _opts(std::move(opts)) {
    if (_opts.filled.empty())
      _opts.filled = "█";
    if (_opts.track.empty())
      _opts.track = "░";
  }

  progress_bar_node(double value, double max, std::size_t width = 0,
                    std::string label = {})
      : _opts(progress_bar_options{value, max, width, std::move(label)}) {
    if (_opts.filled.empty())
      _opts.filled = "█";
    if (_opts.track.empty())
      _opts.track = "░";
  }

  size measure(const context &ctx) const {
    const line_plan plan = _plan(ctx.width);
    const std::size_t filled_width =
        plan.filled_count * display_width(_opts.filled);
    const std::size_t track_width =
        (plan.bar_width - plan.filled_count) * display_width(_opts.track);
    return {plan.overhead + filled_width + track_width, 1};
  }

  void render(const context &ctx, std::ostream &out) const {
    const line_plan plan = _plan(ctx.width);
    const style filled_style =
        _opts.filled_style.plain() ? ctx.palette.heading : _opts.filled_style;
    const style track_style =
        _opts.track_style.plain() ? ctx.palette.muted : _opts.track_style;

    if (!_opts.label.empty())
      out << _opts.label << ' ';

    if (plan.filled_count > 0)
      detail::write_with_style(out, filled_style,
                               _repeated(_opts.filled, plan.filled_count),
                               ctx.profile, ctx.decorations);
    if (plan.bar_width > plan.filled_count)
      detail::write_with_style(
          out, track_style,
          _repeated(_opts.track, plan.bar_width - plan.filled_count),
          ctx.profile, ctx.decorations);

    out << ' ' << plan.percent_text << '\n';
  }

private:
  struct line_plan {
    std::size_t bar_width{1};
    std::size_t filled_count{};
    std::size_t overhead{};
    std::string percent_text{"0%"};
  };

  static std::string _repeated(std::string_view glyph, std::size_t count) {
    std::string out;
    out.reserve(glyph.size() * count);
    for (std::size_t i = 0; i < count; ++i)
      out.append(glyph);
    return out;
  }

  // Ratio clamped to [0, 1]: non-positive or NaN inputs read as empty,
  // value >= max (including infinities) reads as full.
  double _ratio() const noexcept {
    if (std::isnan(_opts.max) || _opts.max <= 0)
      return 0;
    if (std::isnan(_opts.value) || _opts.value <= 0)
      return 0;
    if (_opts.value >= _opts.max)
      return 1;
    const double ratio = _opts.value / _opts.max;
    if (std::isnan(ratio) || ratio <= 0)
      return 0;
    if (ratio >= 1 || std::isinf(ratio))
      return 1;
    return ratio;
  }

  line_plan _plan(std::size_t ctx_width) const {
    const double ratio = _ratio();
    long percent = std::lround(ratio * 100.0);
    if (percent < 0)
      percent = 0;
    if (percent > 100)
      percent = 100;

    line_plan plan;
    plan.percent_text = std::to_string(percent) + "%";
    plan.overhead = plan.percent_text.size() + 1;
    if (!_opts.label.empty())
      plan.overhead += display_width(_opts.label) + 1;

    std::size_t desired = _opts.width;
    if (desired == 0) {
      desired = ctx_width > plan.overhead ? ctx_width - plan.overhead : 1;
    } else if (ctx_width > plan.overhead) {
      const std::size_t available = ctx_width - plan.overhead;
      if (desired > available)
        desired = available;
    }
    if (desired == 0)
      desired = 1;
    plan.bar_width = desired;

    long filled = std::lround(ratio * static_cast<double>(desired));
    if (filled < 0)
      filled = 0;
    if (filled > static_cast<long>(desired))
      filled = static_cast<long>(desired);
    plan.filled_count = static_cast<std::size_t>(filled);
    return plan;
  }

  progress_bar_options _opts;
};

inline progress_bar_node progress_bar(progress_bar_options opts) {
  return progress_bar_node{std::move(opts)};
}

inline progress_bar_node progress_bar(double value, double max,
                                      std::size_t width = 0,
                                      std::string label = {}) {
  return progress_bar_node{value, max, width, std::move(label)};
}

// --- spinner --------------------------------------------------------------

enum class spinner_style : std::uint8_t { braille, ascii };

struct spinner_glyphs {
  std::span<const std::string_view> frames;
};

inline constexpr std::array<std::string_view, 10> braille_spinner_frames{{
    "⠋",
    "⠙",
    "⠹",
    "⠸",
    "⠼",
    "⠴",
    "⠦",
    "⠧",
    "⠇",
    "⠏",
}};

inline constexpr std::array<std::string_view, 4> ascii_spinner_frames{{
    "|",
    "/",
    "-",
    "\\",
}};

inline constexpr spinner_glyphs glyphs_for(spinner_style which) noexcept {
  switch (which) {
  case spinner_style::ascii:
    return spinner_glyphs{
        std::span<const std::string_view>{ascii_spinner_frames}};
  case spinner_style::braille:
  default:
    return spinner_glyphs{
        std::span<const std::string_view>{braille_spinner_frames}};
  }
}

// The frame shown for an explicit frame index (wraps modulo the set size).
inline std::string_view spinner_frame(spinner_style which,
                                      std::size_t frame) noexcept {
  const spinner_glyphs glyphs = glyphs_for(which);
  if (glyphs.frames.empty())
    return "|";
  return glyphs.frames[frame % glyphs.frames.size()];
}

struct spinner_options {
  spinner_style set{spinner_style::braille};
  // Explicit frame index; the caller owns any clock or timer.
  std::size_t frame{0};
  std::string label{};
  // Plain falls back to `context.palette.heading`.
  style accent{};
};

class spinner_node {
public:
  explicit spinner_node(spinner_options opts) : _opts(std::move(opts)) {}

  spinner_node(std::size_t frame, spinner_style set = spinner_style::braille)
      : _opts(spinner_options{set, frame}) {}

  size measure(const context &ctx) const {
    std::size_t width = display_width(_glyph());
    if (!_opts.label.empty())
      width += 1 + display_width(_opts.label);
    (void)ctx;
    return {width, 1};
  }

  void render(const context &ctx, std::ostream &out) const {
    const style accent =
        _opts.accent.plain() ? ctx.palette.heading : _opts.accent;
    detail::write_with_style(out, accent, _glyph(), ctx.profile,
                             ctx.decorations);
    if (!_opts.label.empty())
      out << ' ' << _opts.label;
    out << '\n';
  }

private:
  std::string_view _glyph() const noexcept {
    return spinner_frame(_opts.set, _opts.frame);
  }

  spinner_options _opts;
};

inline spinner_node spinner(spinner_options opts = {}) {
  return spinner_node{std::move(opts)};
}

inline spinner_node spinner(std::size_t frame,
                            spinner_style set = spinner_style::braille) {
  return spinner_node{frame, set};
}

// --- live_region ----------------------------------------------------------

struct live_region_options {
  // Overrides terminal/decoration detection when set; nullopt auto-detects.
  std::optional<bool> interactive{};
};

// Single-line live writer for a stream.
//
// Interactive (a real terminal with decorations enabled): the first
// update hides the cursor and writes the line without a newline, later
// updates move back over the previous line, clear it, and rewrite it.
// Every update flushes. finish() terminates the final line and shows
// the cursor again; the destructor finishes an unfinished region.
//
// Degraded (non-terminal stream or decorations off): every update is a
// plain terminated line, flushed, and finish() adds nothing. This is
// the path taken for std::ostringstream, files, and pipes.
class live_region {
public:
  explicit live_region(std::ostream &out)
      : _out(&out), _interactive(_detect_interactive(out)) {}

  // `interactive` injects the terminal decision so the rewrite path is
  // testable against a string stream without a real TTY.
  live_region(std::ostream &out, bool interactive)
      : _out(&out), _interactive(interactive) {}

  live_region(std::ostream &out, live_region_options opts)
      : _out(&out),
        _interactive(opts.interactive.has_value() ? *opts.interactive
                                                  : _detect_interactive(out)) {}

  ~live_region() { finish(); }

  live_region(const live_region &) = delete;
  live_region &operator=(const live_region &) = delete;
  live_region(live_region &&) = delete;
  live_region &operator=(live_region &&) = delete;

  void update(std::string_view line) {
    if (!_interactive) {
      *_out << line << '\n';
      _out->flush();
      _finished = false;
      _prev_width = _last_line_width(line);
      return;
    }

    if (_finished || !_started) {
      *_out << ansi::hide_cursor << line;
      _started = true;
      _finished = false;
    } else {
      if (_prev_width > 0)
        *_out << ansi::cursor_back(_prev_width);
      *_out << ansi::clear_line << line;
    }
    _prev_width = _last_line_width(line);
    _out->flush();
  }

  void finish() {
    if (_finished)
      return;
    _finished = true;
    if (!_interactive) {
      _out->flush();
      return;
    }
    if (_started) {
      *_out << '\n' << ansi::show_cursor;
      _out->flush();
    }
    _started = false;
    _prev_width = 0;
  }

  [[nodiscard]] bool interactive() const noexcept { return _interactive; }
  [[nodiscard]] bool finished() const noexcept { return _finished; }

private:
  static bool _detect_interactive(const std::ostream &out) {
    return platform::is_terminal(out) &&
           detect_color_for_stream(out).decorations;
  }

  static std::size_t _last_line_width(std::string_view line) {
    const std::size_t newline = line.rfind('\n');
    if (newline == std::string_view::npos)
      return display_width(line);
    return display_width(line.substr(newline + 1));
  }

  std::ostream *_out;
  bool _interactive;
  bool _started{false};
  bool _finished{false};
  std::size_t _prev_width{0};
};

} // namespace petal::render
