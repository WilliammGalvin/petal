#include <array>
#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <petal/input/args_parser.hpp>
#include <petal/input/command_parser.hpp>
#include <petal/output/help.hpp>
#include <petal/output/print.hpp>
#include <petal/output/text.hpp>
#include <petal/petal.hpp>
#include <petal/render.hpp>
#include <petal/ui/bool_input.hpp>
#include <petal/ui/line_input.hpp>
#include <petal/ui/multi_input.hpp>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

int failures = 0;

#define CHECK(cond)                                                            \
  do {                                                                         \
    if (!(cond)) {                                                             \
      std::cerr << "FAIL " << __FILE__ << ':' << __LINE__ << ": " << #cond     \
                << '\n';                                                       \
      ++failures;                                                              \
    }                                                                          \
  } while (false)

struct argv_holder {
  std::vector<std::string> storage;
  std::vector<char *> argv;
};

argv_holder make_argv(std::initializer_list<std::string_view> args) {
  argv_holder holder;
  holder.storage.emplace_back("petal-tests");
  for (const std::string_view arg : args)
    holder.storage.emplace_back(arg);

  holder.argv.reserve(holder.storage.size());
  for (std::string &arg : holder.storage)
    holder.argv.push_back(arg.data());

  return holder;
}

void test_args_parser() {
  auto holder = make_argv({"run", "--verbose", "--out=file.txt", "-abc", "--",
                           "--not-a-flag", "-"});
  petal::args_parser parser{static_cast<int>(holder.argv.size()),
                            holder.argv.data()};

  CHECK(parser.program_name() == "petal-tests");
  CHECK(parser.raw_args().size() == 7);

  const auto &args = parser.args();
  CHECK(args.size() == 8);

  CHECK(args[0].type == petal::arg_type::positional);
  CHECK(args[0].content == "run");
  CHECK(!args[0].value.has_value());

  CHECK(args[1].type == petal::arg_type::long_flag);
  CHECK(args[1].content == "verbose");
  CHECK(!args[1].value.has_value());

  CHECK(args[2].type == petal::arg_type::long_flag);
  CHECK(args[2].content == "out");
  CHECK(args[2].value.has_value());
  CHECK(*args[2].value == "file.txt");

  CHECK(args[3].type == petal::arg_type::short_flag);
  CHECK(args[3].content == "a");
  CHECK(args[4].content == "b");
  CHECK(args[5].content == "c");

  CHECK(args[6].type == petal::arg_type::positional);
  CHECK(args[6].content == "--not-a-flag");

  CHECK(args[7].type == petal::arg_type::positional);
  CHECK(args[7].content == "-");
}

void test_style() {
  const auto bright =
      petal::with_style("x", petal::style{.fg = petal::color::bright_red});
  CHECK(bright.st.fg == petal::color::bright_red);
  CHECK(bright.st.fg == petal::color::ansi16(9));
  CHECK(bright.st.bg == petal::color::default_bg);

  const auto combined =
      petal::with_text(petal::with_text("x", petal::text_modifier::bold),
                       petal::text_modifier::underline);
  CHECK(petal::has_flag(combined.st.tm, petal::text_modifier::bold));
  CHECK(petal::has_flag(combined.st.tm, petal::text_modifier::underline));

  const std::string codes = petal::to_string(combined.st.tm);
  CHECK(codes.find("\033[1m") != std::string::npos);
  CHECK(codes.find("\033[4m") != std::string::npos);
}

constexpr std::array<petal::option, 6> parse_options{{
    {.long_name = "output",
     .short_name = 'o',
     .description = "Output file",
     .value_name = "FILE",
     .flags = petal::option_flag::takes_value},
    {.long_name = "verbose",
     .short_name = 'v',
     .description = "Verbosity",
     .flags = petal::option_flag::counted},
    {.long_name = "include",
     .short_name = 'I',
     .description = "Include path",
     .value_name = "PATH",
     .flags = petal::option_flag::takes_value | petal::option_flag::repeatable},
    {.long_name = "color",
     .description = "Colour output",
     .default_value = "true",
     .flags = petal::option_flag::negatable},
    {.long_name = "jobs",
     .short_name = 'j',
     .description = "Parallel jobs",
     .value_name = "N",
     .default_value = "4",
     .flags = petal::option_flag::takes_value},
    {.long_name = "dry-run",
     .description = "Do not write",
     .flags = petal::option_flag::none},
}};

constexpr std::array<petal::positional, 2> parse_positionals{{
    {.name = "input", .description = "Input file", .required = true},
    {.name = "rest", .description = "More inputs", .variadic = true},
}};

constexpr petal::command parse_spec{
    .name = "test",
    .description = "Parser test",
    .options = parse_options,
    .positionals = parse_positionals,
    .handler = nullptr,
};

petal::parse_result parse_with(const petal::command &spec,
                               std::initializer_list<std::string_view> args) {
  const std::vector<std::string_view> storage{args};
  return petal::parse_command(storage, spec);
}

void test_parse_values() {
  auto result =
      parse_with(parse_spec, {"-o", "out.txt", "-vvv", "--include=a",
                              "--include", "b", "--no-color", "in", "x", "y"});
  CHECK(result);
  if (!result)
    return;

  const petal::command_context &ctx = *result.context;
  CHECK(ctx.value("output").value() == "out.txt");
  CHECK(ctx.value_as<std::string>("output").value() == "out.txt");
  CHECK(ctx.value_as<bool>("color") == false);
  CHECK(ctx.count("verbose") == 3);
  CHECK(ctx.values("include").size() == 2);
  CHECK(ctx.values("include")[0] == "a");
  CHECK(ctx.values("include")[1] == "b");
  CHECK(!ctx.flag("color"));
  CHECK(ctx.value("jobs").value() == "4");
  CHECK(!ctx.flag("dry-run"));
  CHECK(ctx.positionals().size() == 3);
  CHECK(ctx.positionals()[0] == "in");
  CHECK(ctx.positionals()[2] == "y");
  CHECK(ctx.raw().size() == 10);
}

void test_parse_defaults() {
  auto result = parse_with(parse_spec, {"in"});
  CHECK(result);
  if (!result)
    return;

  const petal::command_context &ctx = *result.context;
  CHECK(ctx.flag("color"));
  CHECK(ctx.count("verbose") == 0);
  CHECK(ctx.values("include").empty());
  CHECK(!ctx.value("output").has_value());
  CHECK(ctx.value_as<int>("jobs") == 4);
  CHECK(ctx.value_as<bool>("color") == true);
}

void test_parse_attached_values() {
  auto short_attached = parse_with(parse_spec, {"-ojunk", "in"});
  CHECK(short_attached);
  CHECK(short_attached.context->value("output").value() == "junk");

  auto short_equals = parse_with(parse_spec, {"-j=9", "in"});
  CHECK(short_equals);
  CHECK(short_equals.context->value("jobs").value() == "9");

  auto long_equals = parse_with(parse_spec, {"--output=file", "in"});
  CHECK(long_equals);
  CHECK(long_equals.context->value("output").value() == "file");

  auto short_empty = parse_with(parse_spec, {"-o=", "in"});
  CHECK(short_empty);
  CHECK(short_empty.context->value("output").has_value());
  CHECK(short_empty.context->value("output").value().empty());

  auto long_empty = parse_with(parse_spec, {"--output=", "in"});
  CHECK(long_empty);
  CHECK(long_empty.context->value("output").has_value());
  CHECK(long_empty.context->value("output").value().empty());

  auto cluster = parse_with(parse_spec, {"-vvj4", "in"});
  CHECK(cluster);
  CHECK(cluster.context->count("verbose") == 2);
  CHECK(cluster.context->value("jobs").value() == "4");

  auto repeated = parse_with(parse_spec, {"-I", "a", "-Ib", "in"});
  CHECK(repeated);
  CHECK(repeated.context->values("include").size() == 2);
  CHECK(repeated.context->values("include")[0] == "a");
  CHECK(repeated.context->values("include")[1] == "b");
}

constexpr std::array<petal::option, 3> cluster_options{{
    {.long_name = "run", .short_name = 'r', .description = "Run it"},
    {.long_name = "list", .short_name = 'l', .description = "List it"},
    {.long_name = "output",
     .short_name = 'o',
     .description = "Output file",
     .value_name = "FILE",
     .flags = petal::option_flag::takes_value},
}};

constexpr petal::command cluster_spec{
    .name = "cluster",
    .description = "Cluster test",
    .options = cluster_options,
    .handler = nullptr,
};

void test_short_clusters() {
  // -rl style: two plain flags combine, in either order.
  auto both = parse_with(cluster_spec, {"-rl"});
  CHECK(both);
  CHECK(both.context->flag("run"));
  CHECK(both.context->flag("list"));
  CHECK(!both.context->value("output").has_value());

  auto reversed = parse_with(cluster_spec, {"-lr"});
  CHECK(reversed);
  CHECK(reversed.context->flag("run"));
  CHECK(reversed.context->flag("list"));

  auto single = parse_with(cluster_spec, {"-r"});
  CHECK(single);
  CHECK(single.context->flag("run"));
  CHECK(!single.context->flag("list"));

  // A trailing value flag consumes the next argument...
  auto separate = parse_with(cluster_spec, {"-rlo", "out.txt"});
  CHECK(separate);
  CHECK(separate.context->flag("run"));
  CHECK(separate.context->flag("list"));
  CHECK(separate.context->value("output").value() == "out.txt");

  // ...an attached value...
  auto attached = parse_with(cluster_spec, {"-rolout"});
  CHECK(attached);
  CHECK(attached.context->flag("run"));
  CHECK(!attached.context->flag("list"));
  CHECK(attached.context->value("output").value() == "lout");

  // ...or an = value.
  auto equals = parse_with(cluster_spec, {"-lo=out.txt"});
  CHECK(equals);
  CHECK(equals.context->flag("list"));
  CHECK(!equals.context->flag("run"));
  CHECK(equals.context->value("output").value() == "out.txt");

  // Errors inside a cluster report the offending short flag.
  auto duplicate = parse_with(cluster_spec, {"-rr"});
  CHECK(!duplicate);
  CHECK(duplicate.code == petal::parse_error_code::duplicate_option);

  auto unknown = parse_with(cluster_spec, {"-rz"});
  CHECK(!unknown);
  CHECK(unknown.code == petal::parse_error_code::unknown_option);
  CHECK(unknown.message.find("-z") != std::string::npos);

  // Clusters stop being options after `--`.
  auto terminated = parse_with(cluster_spec, {"--", "-rl"});
  CHECK(terminated);
  CHECK(!terminated.context->flag("run"));
  CHECK(terminated.context->positionals().size() == 1);
  CHECK(terminated.context->positionals()[0] == "-rl");

  // A counted flag can lead a cluster ending in a value flag.
  auto counted = parse_with(parse_spec, {"-vo", "o.txt", "in"});
  CHECK(counted);
  CHECK(counted.context->count("verbose") == 1);
  CHECK(counted.context->value("output").value() == "o.txt");
  CHECK(counted.context->positionals().size() == 1);
}

void test_parse_terminator_and_positionals() {
  auto interspersed = parse_with(parse_spec, {"in", "-v", "x", "--jobs", "2"});
  CHECK(interspersed);
  CHECK(interspersed.context->positionals().size() == 2);
  CHECK(interspersed.context->positionals()[0] == "in");
  CHECK(interspersed.context->positionals()[1] == "x");
  CHECK(interspersed.context->count("verbose") == 1);
  CHECK(interspersed.context->value("jobs").value() == "2");

  auto terminated = parse_with(parse_spec, {"--", "--output"});
  CHECK(terminated);
  CHECK(terminated.context->positionals().size() == 1);
  CHECK(terminated.context->positionals()[0] == "--output");
  CHECK(!terminated.context->value("output").has_value());

  auto dash = parse_with(parse_spec, {"-", "in"});
  CHECK(dash);
  CHECK(dash.context->positionals().size() == 2);
  CHECK(dash.context->positionals()[0] == "-");

  auto variadic = parse_with(parse_spec, {"a", "b", "c"});
  CHECK(variadic);
  CHECK(variadic.context->positionals().size() == 3);
}

void test_parse_errors() {
  auto unknown_long = parse_with(parse_spec, {"--nope", "in"});
  CHECK(!unknown_long);
  CHECK(unknown_long.code == petal::parse_error_code::unknown_option);
  CHECK(unknown_long.message.find("--nope") != std::string::npos);

  auto unknown_short = parse_with(parse_spec, {"-Z", "in"});
  CHECK(!unknown_short);
  CHECK(unknown_short.code == petal::parse_error_code::unknown_option);

  auto missing_value = parse_with(parse_spec, {"--output"});
  CHECK(!missing_value);
  CHECK(missing_value.code == petal::parse_error_code::missing_value);

  auto duplicate = parse_with(parse_spec, {"-o", "a", "-o", "b", "in"});
  CHECK(!duplicate);
  CHECK(duplicate.code == petal::parse_error_code::duplicate_option);

  auto missing_positional = parse_with(parse_spec, {});
  CHECK(!missing_positional);
  CHECK(missing_positional.code ==
        petal::parse_error_code::missing_required_positional);

  static constexpr std::array<petal::option, 1> required_options{{
      {.long_name = "level",
       .short_name = 'l',
       .description = "Level",
       .value_name = "N",
       .flags = petal::option_flag::takes_value | petal::option_flag::required},
  }};
  static constexpr petal::command required_spec{
      .name = "req",
      .description = "",
      .options = required_options,
      .handler = nullptr,
  };

  auto missing_option = parse_with(required_spec, {});
  CHECK(!missing_option);
  CHECK(missing_option.code ==
        petal::parse_error_code::missing_required_option);

  auto supplied = parse_with(required_spec, {"--level", "2"});
  CHECK(supplied);
  CHECK(supplied.context->value("level").value() == "2");

  static constexpr std::array<petal::positional, 1> one_positional{{
      {.name = "only", .description = ""},
  }};
  static constexpr petal::command one_spec{
      .name = "one",
      .description = "",
      .positionals = one_positional,
      .handler = nullptr,
  };

  auto too_many = parse_with(one_spec, {"a", "b"});
  CHECK(!too_many);
  CHECK(too_many.code == petal::parse_error_code::too_many_positionals);
}

struct capture_state {
  bool verbose{false};
  int verbose_count{0};
  std::string name;
  std::size_t positionals{0};
  std::size_t raw{0};
};

capture_state capture;

int go_handler(const petal::command_context &ctx) {
  capture.verbose = ctx.flag("verbose");
  capture.verbose_count = ctx.count("verbose");
  capture.name = std::string{ctx.value("name").value_or("")};
  capture.positionals = ctx.positionals().size();
  capture.raw = ctx.raw().size();
  return 5;
}

constexpr std::array<petal::option, 2> go_options{{
    {.long_name = "verbose",
     .short_name = 'v',
     .description = "Verbose",
     .flags = petal::option_flag::counted},
    {.long_name = "name",
     .short_name = 'N',
     .description = "Name",
     .value_name = "NAME",
     .default_value = "world",
     .flags = petal::option_flag::takes_value},
}};

constexpr std::array<petal::command, 1> go_commands{{
    {.name = "go",
     .description = "Run the thing",
     .options = go_options,
     .handler = &go_handler},
}};

struct go_config {
  static constexpr std::string_view name = "demo";
  static constexpr petal::help_style help{.layout =
                                              petal::help_layout::vertical};
  static constexpr std::array<petal::command, 1> commands = go_commands;
};

using go_cli = petal::cli<go_config>;

void test_cli_dispatch() {
  capture = {};
  std::ostringstream out;
  std::ostringstream err;

  std::vector<std::string_view> args{"go", "-vv", "--name", "Ada"};
  CHECK(go_cli::dispatch(args, out, err) == 5);
  CHECK(capture.verbose);
  CHECK(capture.verbose_count == 2);
  CHECK(capture.name == "Ada");
  CHECK(capture.raw == 3);
  CHECK(out.str().empty());

  capture = {};
  out.str({});
  std::vector<std::string_view> bad{"go", "--bogus"};
  CHECK(go_cli::dispatch(bad, out, err) == go_cli::exit_usage);
  CHECK(capture.verbose_count == 0);
  CHECK(err.str().find("unknown option") != std::string::npos);

  capture = {};
  out.str({});
  err.str({});
  std::vector<std::string_view> command_help{"go", "--help"};
  CHECK(go_cli::dispatch(command_help, out, err) == go_cli::exit_ok);
  CHECK(out.str().find("Usage: demo go") != std::string::npos);
  CHECK(capture.raw == 0);

  out.str({});
  std::vector<std::string_view> help_command{"help", "go"};
  CHECK(go_cli::dispatch(help_command, out, err) == go_cli::exit_ok);
  CHECK(out.str().find("Usage: demo go") != std::string::npos);

  out.str({});
  std::vector<std::string_view> general_help{"help"};
  CHECK(go_cli::dispatch(general_help, out, err) == go_cli::exit_ok);
  CHECK(out.str().find("Commands:") != std::string::npos);
  CHECK(out.str().find("go") != std::string::npos);

  out.str({});
  std::vector<std::string_view> unknown{"nope"};
  CHECK(go_cli::dispatch(unknown, out, err) == go_cli::exit_usage);
  CHECK(err.str().find("unknown command") != std::string::npos);

  err.str({});
  std::vector<std::string_view> none;
  CHECK(go_cli::dispatch(none, out, err) == go_cli::exit_usage);
  CHECK(err.str().find("Usage: demo") != std::string::npos);

  [[maybe_unused]] petal::cli<> empty_app{};
  static_assert(petal::cli<>::command_count() == 0);
  static_assert(go_cli::command_count() == 1);
  CHECK(go_cli::find("go") != nullptr);
  CHECK(go_cli::find("nope") == nullptr);

  std::ostringstream empty_out;
  std::ostringstream empty_err;
  std::vector<std::string_view> empty_help{"help"};
  CHECK(petal::cli<>::dispatch(empty_help, empty_out, empty_err) ==
        petal::exit_ok);
  CHECK(empty_out.str().find("Commands:") != std::string::npos);
}

constexpr std::array<petal::option, 4> sample_options{{
    {.long_name = "alpha", .short_name = 'a', .description = "Alpha option"},
    {.long_name = "beta", .short_name = 'b', .description = "Beta option"},
    {.long_name = "gamma", .short_name = 'g', .description = "Gamma option"},
    {.long_name = "delta", .short_name = 'd', .description = "Delta option"},
}};

constexpr std::array<petal::positional, 1> sample_positionals{{
    {.name = "input", .description = "Input file", .required = true},
}};

constexpr petal::command sample_command{
    .name = "sample",
    .description = "A sample command",
    .options = sample_options,
    .positionals = sample_positionals,
    .handler = nullptr,
};

std::string command_help(petal::help_layout layout, std::size_t width) {
  petal::help_style style{};
  style.layout = layout;
  style.show_defaults = false;

  std::ostringstream out;
  petal::render_command_help(out, "demo", sample_command, style, width);
  return out.str();
}

std::string line_containing(const std::string &text, std::string_view needle) {
  const std::size_t start = text.find(needle);
  if (start == std::string::npos)
    return {};
  const std::size_t end = text.find('\n', start);
  return text.substr(start, end == std::string::npos ? end : end - start);
}

std::size_t max_line_length(const std::string &text) {
  std::size_t longest = 0;
  std::size_t start = 0;
  while (start <= text.size()) {
    const std::size_t end = text.find('\n', start);
    const std::size_t stop = end == std::string::npos ? text.size() : end;
    if (stop - start > longest)
      longest = stop - start;
    if (end == std::string::npos)
      break;
    start = end + 1;
  }
  return longest;
}

void test_help_layouts() {
  const std::string vertical = command_help(petal::help_layout::vertical, 80);
  CHECK(vertical.find("Usage: demo sample [options] <input>") !=
        std::string::npos);
  CHECK(vertical.find("Arguments:") != std::string::npos);
  CHECK(vertical.find("Input file") != std::string::npos);
  CHECK(vertical.find("-a, --alpha") != std::string::npos);
  CHECK(vertical.find("-h, --help") != std::string::npos);
  CHECK(line_containing(vertical, "--alpha").find("--beta") ==
        std::string::npos);
  CHECK(max_line_length(vertical) <= 80);

  const std::string horizontal =
      command_help(petal::help_layout::horizontal, 160);
  const std::string wide_row = line_containing(horizontal, "--alpha");
  CHECK(wide_row.find("--beta") != std::string::npos);
  CHECK(wide_row.find("--gamma") != std::string::npos);
  CHECK(wide_row.find("--delta") != std::string::npos);
  CHECK(max_line_length(horizontal) <= 160);

  const std::string narrow = command_help(petal::help_layout::horizontal, 40);
  CHECK(line_containing(narrow, "--alpha").find("--beta") == std::string::npos);
  CHECK(max_line_length(narrow) <= 40);

  const std::string automatic = command_help(petal::help_layout::auto_, 160);
  CHECK(line_containing(automatic, "--alpha").find("--beta") !=
        std::string::npos);
}

void test_help_defaults_and_usage() {
  static constexpr std::array<petal::option, 1> options{{
      {.long_name = "jobs",
       .short_name = 'j',
       .description = "Parallel jobs",
       .value_name = "N",
       .default_value = "4",
       .flags = petal::option_flag::takes_value},
  }};
  static constexpr petal::command cmd{
      .name = "build",
      .description = "Build things",
      .options = options,
      .usage = "demo build <override>",
      .handler = nullptr,
  };

  petal::help_style style{};
  style.show_defaults = true;
  std::ostringstream out;
  petal::render_command_help(out, "demo", cmd, style, 80);
  CHECK(out.str().find("Usage: demo build <override>") != std::string::npos);
  CHECK(out.str().find("[default: 4]") != std::string::npos);

  style.show_defaults = false;
  out.str({});
  petal::render_command_help(out, "demo", cmd, style, 80);
  CHECK(out.str().find("[default: 4]") == std::string::npos);
}

void test_general_help() {
  std::ostringstream out;
  petal::render_help(out, "demo", go_commands, petal::help_style{}, 80);
  CHECK(out.str().find("Usage: demo <command> [args...]") != std::string::npos);
  CHECK(out.str().find("Commands:") != std::string::npos);
  CHECK(out.str().find("go") != std::string::npos);
  CHECK(out.str().find("help") != std::string::npos);
}

// --- Compile-time customization: spec/style/theme/layout are constexpr.
static_assert(petal::option{.long_name = "jobs"}.long_name == "jobs");
static_assert(petal::positional{.name = "in", .required = true}.required);
static_assert(petal::help_style{.layout = petal::help_layout::vertical}
                  .layout == petal::help_layout::vertical);
static_assert(petal::style{.fg = petal::color::red}.fg == petal::color::red);
static_assert(petal::render::themes::plain.border.fg ==
              petal::color::default_fg);
static_assert(petal::render::themes::dark.heading.tm ==
              petal::text_modifier::bold);
static_assert(petal::render::spacing{3}.value == 3);
static_assert(petal::render::padding{.left = 2}.left == 2);

void test_constexpr_customization() {
  // Custom help_style: vertical layout, narrow max_width, custom indent/gap,
  // defaults hidden.
  petal::help_style custom{};
  custom.layout = petal::help_layout::vertical;
  custom.max_width = 40;
  custom.indent = 4;
  custom.column_gap = 4;
  custom.show_defaults = false;
  CHECK(custom.layout == petal::help_layout::vertical);
  CHECK(custom.max_width == 40);

  std::ostringstream styled;
  petal::render_command_help(styled, "demo", sample_command, custom, 40);
  CHECK(styled.str().find("Usage: demo sample [options] <input>") !=
        std::string::npos);
  CHECK(styled.str().find("[default:") == std::string::npos);
  CHECK(max_line_length(styled.str()) <= 40);

  // Custom theme: constexpr-constructible, accepted by the renderer.
  constexpr petal::render::theme accent{
      .border = petal::style{.fg = petal::color::blue},
      .heading = petal::style{.fg = petal::color::cyan,
                              .tm = petal::text_modifier::bold},
      .option = petal::style{.fg = petal::color::yellow},
      .description = petal::style{.fg = petal::color::default_fg},
      .muted = petal::style{.fg = petal::color::green},
  };
  static_assert(accent.heading.fg == petal::color::cyan);
  static_assert(accent.option.fg == petal::color::yellow);
  CHECK(accent.border.fg == petal::color::blue);
  const std::string themed = petal::render::render_to_string(
      petal::render::text("hi"), {.width = 10, .palette = &accent});
  CHECK(themed == "hi\n");

  // Custom usage + epilog overrides.
  static constexpr std::array<petal::option, 1> usage_options{{
      {.long_name = "force",
       .short_name = 'f',
       .description = "Force it",
       .flags = petal::option_flag::none},
  }};
  static constexpr petal::command usage_cmd{
      .name = "deploy",
      .description = "Deploy things",
      .options = usage_options,
      .usage = "demo deploy [--force] <env>",
      .epilog = "Run `demo help deploy` for details.",
      .handler = nullptr,
  };
  std::ostringstream usage_out;
  petal::render_command_help(usage_out, "demo", usage_cmd, petal::help_style{},
                             80);
  CHECK(usage_out.str().find("Usage: demo deploy [--force] <env>") !=
        std::string::npos);
  CHECK(usage_out.str().find("Run `demo help deploy`") != std::string::npos);
}

void test_prompt_fallback() {
  static constexpr std::array<std::string_view, 3> choices{"a", "b", "c"};

  // Valid indexes, including surrounding whitespace.
  {
    std::istringstream in{"0\n"};
    std::ostringstream out;
    petal::multi_input prompt{"pick", choices, 2, in, out};
    CHECK(prompt.get_choice() == 0);
    // The injected output stream receives the prompt text.
    CHECK(out.str().find("pick") != std::string::npos);
    CHECK(out.str().find("a/b/c") != std::string::npos);
  }
  {
    std::istringstream in{" 1 \n"};
    std::ostringstream out;
    petal::multi_input prompt{"pick", choices, 2, in, out};
    CHECK(prompt.get_choice() == 1);
  }

  // EOF, empty line, invalid text, and out-of-range indexes all fall
  // back to the starting index.
  for (const char *input : {"", "\n", "abc\n", "1x\n", "9\n", "-1\n"}) {
    std::istringstream in{input};
    std::ostringstream out;
    petal::multi_input prompt{"pick", choices, 2, in, out};
    CHECK(prompt.get_choice() == 2);
  }

  // The streams-after-label overload deduces a custom label type.
  {
    struct identity_label {
      constexpr std::string_view
      operator()(std::string_view value) const noexcept {
        return value;
      }
    };
    std::istringstream in{"1\n"};
    std::ostringstream out;
    petal::multi_input prompt{"pick", choices, 2, identity_label{}, in, out};
    CHECK(prompt.get_choice() == 1);
    CHECK(out.str().find("pick") != std::string::npos);
  }
}

void test_bool_fallback() {
  // yes forms (case-insensitive) and the numeric form.
  for (const char *input : {"y\n", "yes\n", "YES\n", "Yes\n", "1\n"}) {
    std::istringstream in{input};
    std::ostringstream out;
    CHECK(petal::get_bool_input("Continue?", false, in, out));
  }
  // no forms (case-insensitive) and the numeric form.
  for (const char *input : {"n\n", "no\n", "NO\n", "No\n", "0\n"}) {
    std::istringstream in{input};
    std::ostringstream out;
    CHECK(!petal::get_bool_input("Continue?", true, in, out));
  }

  // EOF, empty line, and unrecognized text fall back to the default.
  for (const char *input : {"", "\n", "maybe\n"}) {
    {
      std::istringstream in{input};
      std::ostringstream out;
      CHECK(petal::get_bool_input("Continue?", true, in, out));
    }
    {
      std::istringstream in{input};
      std::ostringstream out;
      CHECK(!petal::get_bool_input("Continue?", false, in, out));
    }
  }

  // The bool_input class itself takes injected streams, and the
  // injected output stream receives the prompt text.
  {
    std::istringstream in{"yes\n"};
    std::ostringstream out;
    petal::bool_input prompt{"Proceed?", false, in, out};
    CHECK(prompt.get_bool());
    CHECK(out.str().find("Proceed?") != std::string::npos);
  }
}

int alias_handler(const petal::command_context &) {
  return 11;
}

constexpr std::array<std::string_view, 2> alias_names{{"hi", "hello"}};
constexpr std::array<petal::command, 1> alias_commands{{
    {.name = "greet",
     .description = "Greet",
     .aliases = alias_names,
     .handler = &alias_handler},
}};

struct alias_config {
  static constexpr std::string_view name = "demo";
  static constexpr std::array<petal::command, 1> commands = alias_commands;
};

void test_aliases() {
  using alias_cli = petal::cli<alias_config>;
  static_assert(alias_cli::find("greet") != nullptr);
  static_assert(alias_cli::find("hi") == alias_cli::find("greet"));
  static_assert(alias_cli::find("hello") == alias_cli::find("greet"));
  static_assert(alias_cli::find("nope") == nullptr);

  std::ostringstream out;
  std::ostringstream err;
  std::vector<std::string_view> via_alias{"hi"};
  CHECK(alias_cli::dispatch(via_alias, out, err) == 11);
  CHECK(err.str().empty());

  std::ostringstream help_out;
  std::vector<std::string_view> help_args{"help", "hi"};
  CHECK(alias_cli::dispatch(help_args, help_out, err) == alias_cli::exit_ok);
  CHECK(help_out.str().find("Aliases:") != std::string::npos);
  CHECK(help_out.str().find("hi") != std::string::npos);
}

int nested_ls_handler(const petal::command_context &) {
  return 21;
}
int nested_branch_handler(const petal::command_context &) {
  return 22;
}

constexpr std::array<std::string_view, 1> container_aliases{{"c"}};
constexpr std::array<petal::command, 1> container_subs{{
    {.name = "ls", .description = "List", .handler = &nested_ls_handler},
}};
constexpr std::array<petal::command, 1> nested_commands{{
    {.name = "container",
     .description = "Manage",
     .aliases = container_aliases,
     .subcommands = container_subs,
     .handler = nullptr},
}};

struct nested_config {
  static constexpr std::string_view name = "demo";
  static constexpr std::array<petal::command, 1> commands = nested_commands;
};

void test_nested_subcommands() {
  using nested_cli = petal::cli<nested_config>;
  static_assert(nested_cli::find("container") != nullptr);
  static_assert(nested_cli::find("c") == nested_cli::find("container"));

  std::ostringstream out;
  std::ostringstream err;
  std::vector<std::string_view> ls{"container", "ls"};
  CHECK(nested_cli::dispatch(ls, out, err) == 21);

  out.str({});
  err.str({});
  std::vector<std::string_view> alias_path{"c", "ls"};
  CHECK(nested_cli::dispatch(alias_path, out, err) == 21);

  out.str({});
  err.str({});
  std::vector<std::string_view> help_path{"help", "container", "ls"};
  CHECK(nested_cli::dispatch(help_path, out, err) == nested_cli::exit_ok);
  CHECK(out.str().find("Usage: demo container ls") != std::string::npos);

  out.str({});
  err.str({});
  std::vector<std::string_view> bad_sub{"container", "nope"};
  CHECK(nested_cli::dispatch(bad_sub, out, err) == nested_cli::exit_usage);
  CHECK(err.str().find("unknown subcommand") != std::string::npos);

  out.str({});
  err.str({});
  std::vector<std::string_view> branch_help{"container", "--help"};
  CHECK(nested_cli::dispatch(branch_help, out, err) == nested_cli::exit_ok);
  CHECK(out.str().find("Subcommands:") != std::string::npos);
}

int version_handler(const petal::command_context &) {
  return 31;
}

constexpr std::array<petal::command, 1> version_commands{{
    {.name = "go", .description = "Go", .handler = &version_handler},
}};

struct version_config {
  static constexpr std::string_view name = "demo";
  static constexpr std::string_view version = "1.2.3";
  static constexpr std::array<petal::command, 1> commands = version_commands;
};

void test_version() {
  using version_cli = petal::cli<version_config>;
  static_assert(version_cli::version() == "1.2.3");

  std::ostringstream out;
  std::ostringstream err;
  std::vector<std::string_view> v{"version"};
  CHECK(version_cli::dispatch(v, out, err) == version_cli::exit_ok);
  CHECK(out.str() == "demo 1.2.3\n");

  out.str({});
  std::vector<std::string_view> dash{"--version"};
  CHECK(version_cli::dispatch(dash, out, err) == version_cli::exit_ok);
  CHECK(out.str() == "demo 1.2.3\n");

  out.str({});
  std::vector<std::string_view> short_v{"-V"};
  CHECK(version_cli::dispatch(short_v, out, err) == version_cli::exit_ok);
  CHECK(out.str() == "demo 1.2.3\n");

  std::ostringstream help_out;
  std::vector<std::string_view> help{"help"};
  CHECK(version_cli::dispatch(help, help_out, err) == version_cli::exit_ok);
  CHECK(help_out.str().find("version") != std::string::npos);
}

void test_unicode_help_width() {
  static constexpr std::array<petal::option, 1> opts{{
      {.long_name = "jobs",
       .description = "日本語テスト",
       .flags = petal::option_flag::takes_value},
  }};
  static constexpr petal::command cmd{.name = "build",
                                      .description = "Build",
                                      .options = opts,
                                      .handler = nullptr};
  std::ostringstream out;
  petal::render_command_help(out, "demo", cmd, petal::help_style{}, 40);
  // CJK counts 2 columns: wrapping must not exceed the requested width.
  std::size_t start = 0;
  while (start <= out.str().size()) {
    const std::size_t end = out.str().find('\n', start);
    const std::string line =
        out.str().substr(start, end == std::string::npos ? end : end - start);
    CHECK(petal::render::display_width(line) <= 40);
    if (end == std::string::npos)
      break;
    start = end + 1;
  }
}

void test_line_buffer_ops() {
  petal::line_state st;
  CHECK(st.cursor == 0);
  CHECK(!st.erase_before());
  CHECK(!st.erase_at());
  CHECK(!st.move_left());

  st.insert(U'a');
  st.insert(0x65E5U); // CJK, single code point
  st.insert(U'b');
  CHECK(st.text.size() == 3);
  CHECK(st.cursor == 3);
  CHECK(petal::detail::utf8_encode(st.text) == "a\xE6\x97\xA5"
                                               "b");

  CHECK(st.move_left());
  CHECK(st.cursor == 2);
  CHECK(st.erase_before());
  CHECK(st.cursor == 1);
  CHECK(petal::detail::utf8_encode(st.text) == "ab");

  CHECK(st.move_home());
  CHECK(st.cursor == 0);
  CHECK(!st.move_home());
  CHECK(st.erase_at());
  CHECK(petal::detail::utf8_encode(st.text) == "b");
  CHECK(st.cursor == 0);

  CHECK(st.move_end());
  CHECK(st.cursor == 1);
  CHECK(!st.move_end());
  CHECK(!st.move_right());

  st.insert(U' ');
  st.insert(U'x');
  st.insert(U'y');
  CHECK(st.erase_word_before());
  CHECK(petal::detail::utf8_encode(st.text) == "b ");
  CHECK(st.erase_word_before());
  CHECK(petal::detail::utf8_encode(st.text).empty());

  st.insert(U'z');
  CHECK(st.clear());
  CHECK(st.text.empty());
  CHECK(st.cursor == 0);
  CHECK(!st.clear());

  // UTF-8 round trip, including an invalid sequence.
  const std::string mixed = "hi \xE6\x97\xA5\xFF!";
  const std::u32string decoded = petal::detail::utf8_decode(mixed);
  CHECK(decoded.size() == 6); // h, i, space, CJK, U+FFFD, !
  CHECK(decoded[4] == 0xFFFDU);
  CHECK(petal::detail::utf8_encode(decoded) == "hi \xE6\x97\xA5\xEF\xBF\xBD!");
}

void test_text_fallback() {
  // A supplied line is returned as-is.
  {
    std::istringstream in{"grace\n"};
    std::ostringstream out;
    petal::line_input prompt{"Name?", "ada", in, out};
    CHECK(prompt.get_line() == "grace");
    // The injected output stream receives the prompt text.
    CHECK(out.str().find("Name?") != std::string::npos);
  }

  // EOF before any character yields the default value.
  {
    std::istringstream in{""};
    std::ostringstream out;
    petal::line_input prompt{"Name?", "ada", in, out};
    CHECK(prompt.get_line() == "ada");
  }
  {
    std::istringstream in{""};
    std::ostringstream out;
    CHECK(petal::get_text_input("Name?", "bob", in, out) == "bob");
  }
  {
    std::istringstream in{""};
    std::ostringstream out;
    CHECK(petal::get_text_input("Name?", in, out) == "");
  }

  // An empty line is a line: it returns "" rather than the default.
  {
    std::istringstream in{"\n"};
    std::ostringstream out;
    petal::line_input prompt{"Name?", "ada", in, out};
    CHECK(prompt.get_line().empty());
  }

  // CRLF input has its carriage return stripped, and a final line
  // without a trailing newline is still returned.
  {
    std::istringstream in{"grace\r\n"};
    std::ostringstream out;
    petal::line_input prompt{"Name?", "ada", in, out};
    CHECK(prompt.get_line() == "grace");
  }
  {
    std::istringstream in{"grace"};
    std::ostringstream out;
    petal::line_input prompt{"Name?", "ada", in, out};
    CHECK(prompt.get_line() == "grace");
  }
}

int deep_ls_handler(const petal::command_context &) {
  return 31;
}

constexpr std::array<petal::command, 1> deep_level3{{
    {.name = "ls", .description = "List", .handler = &deep_ls_handler},
}};
constexpr std::array<std::string_view, 1> deep_l2_aliases{{"c"}};
constexpr std::array<petal::command, 1> deep_level2{{
    {.name = "container",
     .description = "Manage",
     .aliases = deep_l2_aliases,
     .subcommands = deep_level3,
     .handler = nullptr},
}};
constexpr std::array<petal::command, 1> deep_level1{{
    {.name = "remote",
     .description = "Remote host",
     .subcommands = deep_level2,
     .handler = nullptr},
}};

struct deep_config {
  static constexpr std::string_view name = "demo";
  static constexpr std::array<petal::command, 1> commands = deep_level1;
};

void test_deep_nesting() {
  using deep_cli = petal::cli<deep_config>;
  static_assert(deep_cli::find("remote") != nullptr);
  static_assert(deep_cli::find_sub(*deep_cli::find("remote"), "c") != nullptr);

  std::ostringstream out;
  std::ostringstream err;
  std::vector<std::string_view> args{"remote", "c", "ls"};
  CHECK(deep_cli::dispatch(args, out, err) == 31);
  CHECK(err.str().empty());

  out.str({});
  err.str({});
  std::vector<std::string_view> help_path{"help", "remote", "container", "ls"};
  CHECK(deep_cli::dispatch(help_path, out, err) == deep_cli::exit_ok);
  CHECK(out.str().find("Usage: demo remote container ls") != std::string::npos);

  out.str({});
  err.str({});
  std::vector<std::string_view> bad{"remote", "container", "nope"};
  CHECK(deep_cli::dispatch(bad, out, err) == deep_cli::exit_usage);
  CHECK(err.str().find("unknown subcommand") != std::string::npos);
}

} // namespace

int main() {
  test_args_parser();
  test_style();
  test_parse_values();
  test_parse_defaults();
  test_parse_attached_values();
  test_short_clusters();
  test_parse_terminator_and_positionals();
  test_parse_errors();
  test_cli_dispatch();
  test_help_layouts();
  test_help_defaults_and_usage();
  test_general_help();
  test_constexpr_customization();
  test_prompt_fallback();
  test_bool_fallback();
  test_aliases();
  test_nested_subcommands();
  test_version();
  test_unicode_help_width();
  test_line_buffer_ops();
  test_text_fallback();
  test_deep_nesting();

  if (failures != 0) {
    std::cerr << failures << " check(s) failed\n";
    return EXIT_FAILURE;
  }

  std::cout << "all tests passed\n";
  return EXIT_SUCCESS;
}
