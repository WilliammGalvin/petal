# petal

Pretty CLI library for C++23.

## Features

### CLI input

Commands and options are declared with `constexpr` specs.

Positional arguments may appear before or after options; `--` ends option
parsing.

**Flags and options**:
Long form: `--output file.txt` or `--output=file.txt`
Short form: `-o file.txt`, `-ofile.txt`, or `-o=file.txt`
Boolean flags: `--verbose` or `-v`, also negations like `--no-color`
Combined short flags: `-abc`, equals `-a -b -c`
Counted flags: `-vvv` for verbosity levels
Repeatable options: `--include a --include b`
Required options, defaults, and typed access via `value_as<T>()`

**Help**:
Built-in `help` command and per-command `--help`, generated from the specs.
Option lists render vertically, horizontally, or automatically to the terminal
width. The format is selected with `help_style` in the CLI config.

Not yet implemented: command aliases and nested subcommands like
`docker container ls`.
