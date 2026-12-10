// forge_demo — a fictional deployment CLI showcasing petal under load:
// dark theme, heavy borders, dense tables, live progress steps, prompts.
//
// The CLI table is generated from forge.cli.orchard; the generated header
// is checked in next to this file. Regenerate it with:
//   petal gen examples/forge.cli.orchard -o examples/forge.cli.hpp
// All operations are simulated: nothing here talks to a real cluster.

#include <array>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <petal/output/print.hpp>
#include <petal/petal.hpp>
#include <petal/render.hpp>
#include <petal/ui/bool_input.hpp>
#include <petal/ui/multi_input.hpp>

#include "forge.cli.hpp"

namespace forge_cli {

using namespace petal;
namespace r = petal::render;

namespace {

const r::render_options kDark{.palette = &r::themes::dark};

r::box_options heavy_box(std::string title) {
  r::box_options opts;
  opts.borders = r::border_style::heavy;
  opts.title = std::move(title);
  opts.title_align = r::alignment::left;
  opts.accent = style{.fg = color::cyan};
  opts.pad = r::padding{.left = 2, .right = 2, .top = 1, .bottom = 1};
  return opts;
}

r::table_options heavy_table() {
  r::table_options opts;
  opts.header = true;
  opts.borders = true;
  opts.border = r::border_style::heavy;
  opts.header_style = style{.fg = color::cyan, .tm = text_modifier::bold};
  opts.accent = style{.fg = color::cyan};
  return opts;
}

std::string env_of(std::string_view target) {
  const auto at = target.find('@');
  return at == std::string_view::npos ? "production"
                                      : std::string(target.substr(at + 1));
}

std::string service_of(std::string_view target) {
  const auto at = target.find('@');
  return at == std::string_view::npos ? std::string(target)
                                      : std::string(target.substr(0, at));
}

} // namespace

int cmd_status(const command_context &ctx) {
  r::rule_options head;
  head.label = "forge · eu-west-1";
  head.label_align = r::alignment::left;
  head.accent = style{.fg = color::cyan};
  r::draw(r::rule(head), std::cout, kDark);

  r::draw(r::table({{"SERVICE", "VERSION", "REPLICAS", "HEALTH", "UPTIME"},
                    {"web", "v2.4.1", "3/3", "healthy", "6d 04h"},
                    {"api", "v1.19.0", "4/4", "healthy", "12d 03h"},
                    {"worker", "v0.88.2", "2/2", "degraded", "31m"},
                    {"scheduler", "v3.2.0", "1/1", "healthy", "44d"},
                    {"search", "v5.5.1", "2/2", "healthy", "9d 22h"}},
                   heavy_table()),
          std::cout, kDark);

  std::cout << '\n';
  auto counts = [&](std::size_t i) {
    const std::array<std::pair<std::string_view, std::string_view>, 3> cells{{
        {"services :", "5 running"},
        {"degraded :", "1 (worker)"},
        {"watch    :", ""},
    }};
    const auto &[label, value] = cells[i];
    return r::horizontal(
        r::spacing{1}, r::text(std::string(label), style{.fg = color::cyan}),
        r::text(value.empty() ? (ctx.flag("watch") ? "on" : "off")
                              : std::string(value)));
  };
  r::draw(r::box(r::repeat(3, counts), heavy_box("summary")), std::cout, kDark);
  return 0;
}

int cmd_deploy(const command_context &ctx) {
  const std::string_view target = ctx.positionals().front();
  const std::string service = service_of(target);
  const std::string env = env_of(target);
  const std::string tag{ctx.value("tag").value_or("latest")};
  const int replicas = ctx.value_as<int>("replicas").value_or(3);
  const bool dry = ctx.flag("dry-run");

  r::draw(
      r::box(r::vertical(r::text(service, style{.fg = color::cyan,
                                                .tm = text_modifier::bold}),
                         r::text("environment : " + env),
                         r::text("image       : " + service + ":" + tag),
                         r::text("replicas    : " + std::to_string(replicas))),
             heavy_box("deploy plan")),
      std::cout, kDark);
  std::cout << '\n';

  if (dry) {
    println("dry run — nothing was applied", style{.fg = color::yellow});
    return 0;
  }

  const std::array<std::string, 4> steps{
      "pulling image " + service + ":" + tag, "running migrations (2 pending)",
      "rolling out " + std::to_string(replicas) + " replicas",
      "waiting for health checks"};
  {
    r::live_region live{std::cout};
    for (std::size_t i = 0; i < steps.size(); ++i) {
      live.update("  " + std::string(steps[i]) + "...");
    }
    live.finish();
  }
  r::draw(r::progress_bar(static_cast<double>(steps.size()),
                          static_cast<double>(steps.size()), 30, "deploy"),
          std::cout, kDark);
  std::cout << '\n';

  r::draw(r::table({{"STEP", "RESULT", "DETAIL"},
                    {"pull", "ok", tag},
                    {"migrate", "ok", "2 applied, 0 failed"},
                    {"rollout", "ok",
                     std::to_string(replicas) + " replicas healthy"},
                    {"smoke", "ok", "12/12 checks passed"}},
                   heavy_table()),
          std::cout, kDark);
  println("deployed " + service + " to " + env + " [" + tag + "]",
          style{.fg = color::green, .tm = text_modifier::bold});
  return 0;
}

int cmd_logs(const command_context &ctx) {
  const std::string_view service = ctx.positionals().front();
  const int tail = ctx.value_as<int>("tail").value_or(20);
  const bool errors_only = ctx.flag("errors-only");

  r::rule_options head;
  head.label = "logs · " + std::string(service);
  head.label_align = r::alignment::left;
  head.accent = style{.fg = color::cyan};
  r::draw(r::rule(head), std::cout, kDark);

  struct line {
    std::string_view time;
    bool error;
    std::string_view message;
  };
  static constexpr std::array<line, 6> lines{{
      {"14:02:11", false, "listening on :8080"},
      {"14:02:12", false, "cache warm · 1,204 keys"},
      {"14:03:40", true, "upstream timeout after 2000ms (attempt 1)"},
      {"14:03:41", false, "retry succeeded in 184ms"},
      {"14:05:02", true, "queue depth above threshold: 812"},
      {"14:05:03", false, "autoscaler +1 replica (now 3)"},
  }};

  std::vector<line> shown;
  for (const auto &l : lines)
    if (!errors_only || l.error)
      shown.push_back(l);
  if (static_cast<int>(shown.size()) > tail)
    shown.erase(shown.begin(), shown.end() - tail);

  auto render_line = [&](std::size_t i) {
    const auto &l = shown[i];
    return r::horizontal(
        r::spacing{2},
        r::text(std::string(l.time),
                style{.fg = color::cyan, .tm = text_modifier::dim}),
        r::text(l.error ? "ERROR" : "INFO",
                style{.fg = l.error ? color::red : color::green,
                      .tm = text_modifier::bold}),
        r::text(std::string(l.message)));
  };
  r::draw(r::repeat(shown.size(), render_line), std::cout, kDark);
  return 0;
}

int cmd_rollback(const command_context &ctx) {
  const std::string_view service = ctx.positionals().front();
  static constexpr std::array<std::string_view, 4> versions{
      "v2.4.1  current", "v2.3.2  yesterday, hotfix branch",
      "v2.3.1  last stable", "v2.2.9  known-slow search path"};

  const std::string prompt = "Roll " + std::string(service) + " back to?";
  multi_input pick{prompt, versions, /*starting_idx=*/1};
  const std::size_t chosen = pick.get_choice();
  const bool confirm = get_bool_input("Apply rollback now?", true);
  if (!confirm) {
    println("rollback cancelled — still on v2.4.1", style{.fg = color::yellow});
    return 0;
  }

  r::draw(
      r::box(r::vertical(
                 r::text("service  : " + std::string(service)),
                 r::text("from     : v2.4.1"),
                 r::text("to       : " + std::string(versions[chosen]),
                         style{.fg = color::green, .tm = text_modifier::bold})),
             heavy_box("rollback scheduled")),
      std::cout, kDark);
  return 0;
}

int cmd_cluster_nodes(const command_context &) {
  r::draw(r::table({{"NODE", "ROLE", "CPU", "MEM", "PODS"},
                    {"node-01", "control", "18%", "41%", "11"},
                    {"node-02", "worker", "63%", "72%", "24"},
                    {"node-03", "worker", "55%", "66%", "21"},
                    {"node-04", "worker", "71%", "80%", "26"}},
                   heavy_table()),
          std::cout, kDark);
  return 0;
}

int cmd_cluster_events(const command_context &) {
  r::rule_options head;
  head.label = "recent events";
  head.label_align = r::alignment::left;
  head.accent = style{.fg = color::cyan};
  r::draw(r::rule(head), std::cout, kDark);
  r::draw(r::table({{"WHEN", "EVENT", "DETAIL"},
                    {"09:41", "scale", "worker +1 replica (queue depth)"},
                    {"09:12", "deploy", "api v1.19.0 healthy on 4/4"},
                    {"08:57", "warn", "node-04 disk at 78%"},
                    {"08:30", "backup", "etcd snapshot stored (s3)"}},
                   heavy_table()),
          std::cout, kDark);
  return 0;
}

} // namespace forge_cli

static_assert(forge_cli::app::find("ps") == forge_cli::app::find("status"));
static_assert(forge_cli::app::find("ship") == forge_cli::app::find("deploy"));
static_assert(forge_cli::app::find("infra") == forge_cli::app::find("cluster"));
static_assert(forge_cli::app::version() == "2.4.1");

int main(int argc, char **argv) {
  return forge_cli::run(argc, argv);
}
