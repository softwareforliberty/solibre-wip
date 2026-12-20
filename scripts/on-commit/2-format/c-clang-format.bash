# shellcheck shell=bash
#
# Task: checks the C files' format with clang-format
#
# The C sources and headers outside the C++ folders, to the .clang-format beside
# them.
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH
# Gate check: c format

# The files this check reads besides the gate's own: the C sources and headers
# and the clang-format configs.
# shellcheck disable=SC2034 # The step names it to on_change.
readonly C_FORMAT_INPUTS=('*.c' '*.h' '*.clang-format')

# Checks the C files' format.
check_c_format() {
  on_change 'c format' check C_FORMAT_INPUTS -- \
    dev clang-format --dry-run --Werror "$@"
}
