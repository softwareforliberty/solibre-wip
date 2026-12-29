#!/usr/bin/env bash
#
# Task: runs the tests named while you work, built incrementally
#
# Run one test, or a few, while you work: only what each names, built
# incrementally in the checkout's build tree and run as steps of the
# checkout's instance, as the gate's tests run. The gate runs every test
# before each commit (gate-speed R9).
#
# Usage: scripts/by-hand/run-named-tests.bash <test>...
#
# A test is one of:
#   a Python test file, or a folder of them, such as tools/pathgen/tests;
#   a test program, such as udev-core/test_input_id;
#   a C or C++ source, under tests/ or src/: every test program that
#     compiles it;
#   a header: every test program whose objects include it, as the gate's
#     last build recorded them.
# With no test, it lists the test programs and what each tests.
#
# Exits 0 when every test passes, 1 when one fails, 2 for a usage error or a
# name that matches no test, and 3 when the tests didn't build or collect, so
# ran nothing: never 1, since a test that hasn't run isn't red.
#
# The programs are built in the gate's folder, which holds only key files and
# links (shared-store R25), and run with their counters in the run's own
# folder and no record read or written, so a run never meets a gate run's.
#
# Guides: languages/BASH

set -euo pipefail

# shellcheck source=/dev/null # The gate's functions, checked with it.
source "$(dirname -- "${BASH_SOURCE[0]}")/../on-commit/gate.bash"

readonly TEST_ONE_USAGE='usage: scripts/by-hand/run-named-tests.bash <test>...'

die() {
  printf 'test-one: %s\n' "$1" >&2
  script_log_reason "$1"
  exit 2
}

# Prints each test program, and what it tests, one a line.
list_programs() {
  dev_obj make -s _print-test-programs
}

# Prints the test programs a C or C++ file stands for: those that compile a
# source, or whose objects include a header in the gate's last build.
programs_of() {
  local sources
  case "$1" in
    *.h)
      # The units' header lists name each source, without its extension, that
      # reads the header: the source may be C or C++, so both are given.
      # shellcheck disable=SC2016 # The container's shell expands these.
      sources="$(dev_obj sh -c 'test ! -d "$1" || find "$1" -name "*.d" \
        -exec grep -l -F -- "$2" {} + | sed -n "s|^$1/[^/]*\.objs/\(.*\)\.d$|\1.c \1.cc|p" \
        | tr "\n" " "' sh "$(gate_test_folder)" "$1")" || return
      [[ -z "${sources// /}" ]] \
        || dev_obj make -s _print-test-programs-of SRC="${sources}"
      ;;
    *) dev_obj make -s _print-test-programs-of SRC="$1" ;;
  esac
}

# Builds the given test programs in the gate's folder, then runs them, reading
# and writing no record (R27). Returns 3 when they don't build, since a test
# that didn't compile hasn't run and so isn't red, and 1 when one fails.
run_programs() {
  local status=0
  # One make run builds and runs the programs; the file it makes once they
  # are built tells a build that failed (3) from a test that failed (1).
  # shellcheck disable=SC2016 # The container's shell expands these.
  trimmed_after dev_obj sh -c 'built="$(mktemp -u)" &&
    make -s -j"$(sh scripts/lib/jobs-by-memory.sh compile)" _test-one T="$1" \
      TEST_PROGRAMS="$1" PRUNE_BEFORE_BUILD= TESTDIR="$(mktemp -d)" TEST_OBJ="$2" \
      BUILT="${built}" && exit 0
    test -e "${built}" || exit 3
    exit 1' sh "$*" "$(gate_test_folder)" || status=$?
  return "${status}"
}

# Prints each name given that names no test program (list_programs).
unknown_programs() {
  local known name
  known=" $(list_programs | cut -d ' ' -f 1 | tr '\n' ' ') "
  for name; do
    [[ "${known}" == *" ${name} "* ]] || printf '%s\n' "${name}"
  done
}

# Says why the programs didn't build: a name given that names no test
# program, which exits 2, or else the tests' own code. The names are checked
# only then: listing the programs reads the whole Makefile, about 4 of the
# 12 s a run spent with nothing to build (2026-12-29).
# Arguments:
#   The test programs named, as given.
explain_no_build() {
  local unknown
  unknown="$(unknown_programs "$@")"
  [[ -z "${unknown}" ]] \
    || die "no test program ${unknown//$'\n'/, }; scripts/by-hand/run-named-tests.bash lists them"
  printf '%s\n' "test-one: the tests didn't build, so this isn't red: finish the stub they call" >&2
  script_log_reason 'the tests did not build'
}

# Runs the given Python test files or folders, quietly. Returns 2 when a name
# matches no test or a file holds none, 3 when the tests didn't collect, as a
# file that doesn't import, and 1 when one fails.
run_python() {
  local status=0
  dev_obj /opt/solibre-python/bin/python -m pytest -q -p no:cacheprovider "$@" \
    || status=$?
  case "${status}" in
    4 | 5)
      script_log_reason 'a name matches no Python test'
      return 2
      ;;
    2)
      printf '%s\n' "test-one: the Python tests didn't collect, so this isn't red: finish the stub they call" >&2
      script_log_reason 'the Python tests did not collect'
      return 3
      ;;
    *) return "${status}" ;;
  esac
}

main() {
  cd -- "$(git rev-parse --show-toplevel)"
  set_names
  disk_floor || script_fail 'the disk is nearly full: see the line above' "$?"
  instance::open command || exit
  # shellcheck disable=SC2034 # The gate's dev_obj, sourced above, reads it.
  RUN_OPENED=1
  if (($# == 0)); then
    list_programs
    return
  fi
  local test found
  local -a python=() programs=() named=()
  local -A wanted=()
  for test; do
    case "${test}" in
      *.bats | *.bats::*)
        printf '%s\n' "${TEST_ONE_USAGE}" >&2
        script_log_reason 'the arguments do not match the usage'
        exit 2
        ;;
      *.py) python+=("${test}") ;;
      *.c | *.cc | *.h)
        [[ -f "${test}" ]] || die "no file ${test}"
        mapfile -t found < <(programs_of "${test}")
        if ((${#found[@]} == 0)); then
          [[ "${test}" != *.h ]] || die "no test program includes ${test} in the gate's last build; run scripts/on-commit/gate.bash once, or name a source"
          die "no test program compiles ${test}"
        fi
        programs+=("${found[@]}")
        ;;
      tests/* | tools/*/tests*)
        [[ -d "${test}" ]] || die "no folder ${test}"
        python+=("${test}")
        ;;
      */*)
        named+=("${test}")
        programs+=("${test}")
        ;;
      *)
        printf '%s\n' "${TEST_ONE_USAGE}" >&2
        script_log_reason 'the arguments do not match the usage'
        exit 2
        ;;
    esac
  done
  local status=0 program unique=()
  for program in "${programs[@]}"; do
    [[ -n "${wanted[${program}]+set}" ]] || unique+=("${program}")
    wanted[${program}]=1
  done
  # The highest status of the two runs: a usage error over tests that didn't
  # build, and those over a failed test.
  local part
  if ((${#python[@]} > 0)); then
    part=0
    run_python "${python[@]}" || part=$?
    ((part <= status)) || status="${part}"
  fi
  if ((${#unique[@]} > 0)); then
    part=0
    run_programs "${unique[@]}" || part=$?
    ((part != 3)) || explain_no_build ${named[@]+"${named[@]}"}
    ((part <= status)) || status="${part}"
  fi
  return "${status}"
}

# Runs only when executed, so the tests can source the functions.
if [[ "${BASH_SOURCE[0]}" == "$0" ]]; then
  # shellcheck source=scripts/lib/script-log.sh
  . "$(dirname -- "$0")/../lib/script-log.sh"
  script_log_start --top "$@"
  main "$@"
fi
