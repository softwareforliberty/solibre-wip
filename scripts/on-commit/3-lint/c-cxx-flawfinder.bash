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
# Gate check: c risky functions
# Gate check: c++ risky functions

# Runs flawfinder over the given files, failing on a risky call of level 3 or
# above.
risky_functions() {
  (($# > 0)) || return 0
  dev flawfinder --minlevel=3 --error-level=3 --quiet --dataonly "$@"
}

# The files this check reads besides the gate's own: the C sources it is given.
# shellcheck disable=SC2034 # The step names it to on_change.
readonly C_RISKY_INPUTS=('*.c')

# Finds risky calls in the C sources.
check_c_risky_functions() {
  on_change 'c risky functions' check C_RISKY_INPUTS -- \
    risky_functions "$@"
}

# The files this check reads besides the gate's own: the C++ sources and headers
# it is given.
# shellcheck disable=SC2034 # The step names it to on_change.
readonly CXX_RISKY_INPUTS=('*.cc' '*.h')

# Finds risky calls in the C++ files.
check_cxx_risky_functions() {
  on_change 'c++ risky functions' check CXX_RISKY_INPUTS -- \
    risky_functions "$@"
}
