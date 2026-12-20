# shellcheck shell=bash
#
# Task: checks the C++ files' format with clang-format
#
# The C++ files' format, to the .clang-format beside them.
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH
# Gate check: c++ format

# Checks the format of the given C++ files, to the .clang-format beside them.
cxx_format() {
  (($# > 0)) || return 0
  dev clang-format --dry-run --Werror "$@"
}

# The files this check reads besides the gate's own: the C++ sources and headers
# and the clang-format configs.
# shellcheck disable=SC2034 # The step names it to on_change.
readonly CXX_FORMAT_INPUTS=('*.cc' '*.h' '*.clang-format')

# Checks the C++ files' format.
check_cxx_format() {
  on_change 'c++ format' check CXX_FORMAT_INPUTS -- cxx_format "$@"
}
