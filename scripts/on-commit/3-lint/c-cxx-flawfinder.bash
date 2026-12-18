# shellcheck shell=bash
#
# Task: finds risky C and C++ function calls with flawfinder
#
# flawfinder over the C and C++ files, for calls that are easy to misuse.
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH

# Runs flawfinder over the given files, failing on a risky call of level 3 or
# above.
risky_functions() {
  (($# > 0)) || return 0
  dev flawfinder --minlevel=3 --error-level=3 --quiet --dataonly "$@"
}
