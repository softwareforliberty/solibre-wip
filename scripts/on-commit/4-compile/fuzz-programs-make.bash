# shellcheck shell=bash
#
# Task: builds the fuzz harnesses, so a link that breaks fails the commit
#
# Every fuzz harness compiled and linked, as the audit's fuzz runner builds
# them, through the Makefile's _fuzz-link; none is run. A source a harness
# needs and doesn't list then fails the commit that brought it, in seconds
# once the store has the harnesses' units, not the audit hours later (W106).
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH
# Gate check: fuzz builds

# Builds the fuzz harnesses, when the change touches what the C++ build reads.
check_fuzz_programs() {
  # shellcheck disable=SC2016 # The container's shell expands it.
  on_change 'fuzz builds' check CXX_BUILD_INPUTS -- \
    dev_obj sh -c \
    'make -s "-j$(sh scripts/lib/jobs-by-memory.sh compile)" _fuzz-link'
}
