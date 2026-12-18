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

# Checks the format of the given C++ files, to the .clang-format beside them.
cxx_format() {
  (($# > 0)) || return 0
  dev clang-format --dry-run --Werror "$@"
}
