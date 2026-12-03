// SPDX-License-Identifier: MIT
#pragma once

#include <charconv>
#include <cstddef>
#include <optional>
#include <petal/input/command_spec.hpp>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>

namespace petal {

class command_context {
public:
  command_context() = default;

  command_context(std::span<const option> spec, std::vector<option_state> states,
                  std::vector<std::string_view> positionals,
                  std::span<const std::string_view> raw)
      : _spec(spec), _states(std::move(states)),
        _positionals(std::move(positionals)), _raw(raw.begin(), raw.end()) {}

  std::span<const std::string_view> positionals() const noexcept {
    return _positionals;
  }

  std::span<const std::string_view> raw() const noexcept { return _raw; }

  bool flag(std::string_view long_name) const noexcept {
    const std::size_t index = _find(long_name);
    if (index == npos)
      return false;

    const option &opt = _spec[index];
    const option_state &state = _states[index];
    if (state.seen)
      return !state.negated;

    return !opt.default_value.empty() && parse_bool(opt.default_value);
  }

  int count(std::string_view long_name) const noexcept {
    const std::size_t index = _find(long_name);
    return index == npos ? 0 : _states[index].count;
  }

  std::optional<std::string_view>
  value(std::string_view long_name) const noexcept {
    const std::size_t index = _find(long_name);
    if (index == npos)
      return std::nullopt;

    const option_state &state = _states[index];
    if (!state.values.empty())
      return state.values.back();

    const std::string_view default_value = _spec[index].default_value;
    if (!default_value.empty())
      return default_value;

    return std::nullopt;
  }

  std::span<const std::string_view>
  values(std::string_view long_name) const noexcept {
    const std::size_t index = _find(long_name);
    if (index == npos)
      return {};

    return _states[index].values;
  }

  template <typename T>
  std::optional<T> value_as(std::string_view long_name) const {
    if constexpr (std::is_same_v<T, bool>) {
      const std::size_t index = _find(long_name);
      if (index != npos &&
          !has_flag(_spec[index].flags, option_flag::takes_value))
        return flag(long_name);
    }

    const std::optional<std::string_view> raw = value(long_name);
    if (!raw)
      return std::nullopt;

    if constexpr (std::is_same_v<T, std::string_view>) {
      return *raw;
    } else if constexpr (std::is_same_v<T, std::string>) {
      return std::string{*raw};
    } else if constexpr (std::is_same_v<T, bool>) {
      return parse_bool(*raw);
    } else if constexpr (std::is_integral_v<T> ||
                         std::is_floating_point_v<T>) {
      T out{};
      const char *first = raw->data();
      const char *last = raw->data() + raw->size();
      const auto [ptr, ec] = std::from_chars(first, last, out);
      if (ec != std::errc{} || ptr != last)
        return std::nullopt;

      return out;
    } else {
      static_assert(std::is_same_v<T, std::string_view> ||
                        std::is_same_v<T, std::string> ||
                        std::is_integral_v<T> || std::is_floating_point_v<T>,
                    "petal: value_as<T> supports string, string_view, bool, "
                    "and arithmetic types");
    }
  }

private:
  static constexpr std::size_t npos = static_cast<std::size_t>(-1);

  static bool parse_bool(std::string_view text) noexcept {
    return text == "true" || text == "1" || text == "yes" || text == "on";
  }

  std::size_t _find(std::string_view long_name) const noexcept {
    for (std::size_t i = 0; i < _spec.size(); ++i) {
      if (_spec[i].long_name == long_name)
        return i;
    }

    return npos;
  }

  std::span<const option> _spec{};
  std::vector<option_state> _states;
  std::vector<std::string_view> _positionals;
  std::vector<std::string_view> _raw;
};

} // namespace petal
