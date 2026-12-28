# shellcheck shell=bash
#
# Task: builds the fuzz harnesses, so a link that breaks fails the run
#
# Every fuzz harness compiled and linked, as the audit's fuzz runner builds
# them, through the Makefile's _fuzz-link; none is run. A source a harness
# needs and doesn't list then fails the run (W106). A commit's run leaves
# them to the audit: no later work builds on a harness, and they broke 2
# of 32 refused commits for 75 s to 4 min a commit (files-app, 2026-12-24
# to 28).
#
# When:    in --all and --static runs, and by --only fuzz builds.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH
# Gate check: fuzz builds

# Builds the fuzz harnesses, when the change touches what the C++ build
# reads, in any run but a commit's.
# Globals:
#   GATE_MODE, ONLY_CHECK
check_fuzz_programs() {
  if [[ "${GATE_MODE}" == commit && -z "${ONLY_CHECK}" ]]; then
    printf 'skipped: fuzz builds: the audit builds them\n'
    return 0
  fi
  # shellcheck disable=SC2016 # The container's shell expands it.
  on_change 'fuzz builds' check CXX_BUILD_INPUTS -- \
    dev_obj sh -c \
    'make -s "-j$(sh scripts/lib/jobs-by-memory.sh compile)" _fuzz-link'
}
