#!/bin/sh
#
# Task: runs test programs side by side, but each timed one alone
#
# Runs the test programs whose key files come on stdin, one a line: as many
# at once as the container has processors, then the timed ones (RUN_ALONE)
# one at a time, as their tests time themselves or what they wait for and
# load beside them would fail them. Each program gets a scratch folder and a
# counters folder of its own; its coverage file when GCOVR is 1, and its pass
# record when SOLIBRE_IMAGE_ID is set. What a program prints is kept and
# printed whole when it ends, with its time line, so no two programs' lines
# mix. Every program runs even when one fails, so one run shows every failure.
#
# When:    in the tests of the gate, a full run and test-one.
# How:     run (sh) in the dev container.
# Started: the Makefile's run_tests and _test-one.
#
# Usage: test-run-programs.sh <keys     (or --one <key>, for the script itself)
#
# Environment:
#   TEST_OBJ        the folder of the programs.
#   TESTDIR         the folder each program's scratch folder is made in.
#   COUNTERS_INTO   the folder each program's counters folder is made in.
#   COUNTERS_STRIP  the stage folders GCOV_PREFIX_STRIP takes off.
#   RUN_ALONE       the programs that run alone, by path under TEST_OBJ.
#   NOTES           1 to copy each program's coverage notes from the store.
#   GCOVR           1 to write each program's coverage file, cov.json.
#   GCOV_TOOL       the gcov gcovr runs, when not gcovr's own.
#   SOLIBRE_IMAGE_ID, TEST_DATA_SUM  the pass record's image and data.
#   TEST_REFS_SUM, REFERENCE_READERS  the data with the reference data, and
#                   the programs, by path, whose record holds it in place of
#                   TEST_DATA_SUM (W104).
#   STORE_TOOL      the store's command line, split on spaces.
#   PASSED_LINES    1 to print "passed: <program>" in place of time lines.
#   TEST_JOBS       how many run at once; the processors when empty.
#
# Guides: languages/SH

set -eu

HERE=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
readonly HERE

# shellcheck source=scripts/lib/script-log.sh
. "${HERE}/../lib/script-log.sh"

#######################################
# Runs one program, its key file given, with its coverage and record.
# Returns:
#   1 when the program, its coverage file or its record fails.
#######################################
run_one() {
  _run_one_program="${1%.key}"
  _run_one_name="${_run_one_program#"${TEST_OBJ}"/}"
  _run_one_counters="${COUNTERS_INTO}/${_run_one_name}"
  _run_one_began="$(date +%s)"
  rm -rf -- "${_run_one_counters}" "${_run_one_counters}.cov"
  mkdir -p -- "${_run_one_counters}"
  if [ "${NOTES:-}" = 1 ]; then
    # shellcheck disable=SC2086 # The tool's words split on spaces.
    ${STORE_TOOL} notes --program "$1" --into "${_run_one_counters}" \
      || return 1
  fi
  _run_one_scratch="$(mktemp -d "${TESTDIR}/run.XXXXXX")" || return 1
  GCOV_PREFIX="${_run_one_counters}" GCOV_PREFIX_STRIP="${COUNTERS_STRIP}" \
    "${_run_one_program}" "${_run_one_scratch}" || return 1
  # A failed program's scratch folder stays, for a look at what it left.
  rm -rf -- "${_run_one_scratch}"
  set --
  if [ "${GCOVR:-}" = 1 ]; then
    write_coverage "${_run_one_counters}" || return 1
    set -- --file "${_run_one_counters}.cov/cov.json"
  fi
  if [ -n "${SOLIBRE_IMAGE_ID:-}" ]; then
    _run_one_data="${TEST_DATA_SUM}"
    case " ${REFERENCE_READERS:-} " in
      *" ${_run_one_program} "*) _run_one_data="${TEST_REFS_SUM}" ;;
      *) ;;
    esac
    # shellcheck disable=SC2086 # The tool's words split on spaces.
    ${STORE_TOOL} records pass "${_run_one_program}.key" \
      --data "${_run_one_data}" --image "${SOLIBRE_IMAGE_ID}" "$@" || return 1
  fi
  if [ "${PASSED_LINES:-}" = 1 ]; then
    printf 'passed: %s\n' "${_run_one_name}"
    return 0
  fi
  printf '[%s] ok: test %s (%d s)\n' "$(date '+%Y-%m-%d %H:%M:%S')" \
    "${_run_one_name}" "$(($(date +%s) - _run_one_began))"
}

#######################################
# Writes the coverage file of the counters folder given, beside it, printing
# gcovr's errors only when it fails. gcovr runs gcov in its root, where gcov
# writes and gcovr then deletes a <source>.gcov file for each source, so two
# programs of the same sources would take each other's files there. Each
# program's gcovr therefore has a root of its own: a folder of links to the
# checkout's top entries, through which the sources' relative paths, as the
# compiler recorded them, resolve as they do in the checkout. Its coverage
# file is the same, byte for byte, as one written in the checkout under a
# lock was, and programs no longer wait on each other for it: 443 under the
# lock took 80 minutes of an audit (2026-12-30).
#######################################
write_coverage() {
  case "$1" in
    /*) _write_coverage_counters="$1" ;;
    *) _write_coverage_counters="$(pwd)/$1" ;;
  esac
  _write_coverage_root="${_write_coverage_counters}.cov/root"
  _write_coverage_err="${_write_coverage_counters}.cov/err"
  rm -rf -- "${_write_coverage_root}"
  mkdir -p -- "${_write_coverage_root}" || return 1
  for _write_coverage_entry in "$(pwd)"/* "$(pwd)"/.[!.]*; do
    [ -e "${_write_coverage_entry}" ] || continue
    ln -s -- "${_write_coverage_entry}" "${_write_coverage_root}/" || return 1
  done
  set -- --config "$(pwd)/gcovr.cfg" --root . --fail-under-branch 0 \
    --json "${_write_coverage_counters}.cov/cov.json"
  if [ -n "${GCOV_TOOL:-}" ]; then
    set -- "$@" --gcov-executable "${GCOV_TOOL}"
  fi
  _write_coverage_status=0
  (cd -- "${_write_coverage_root}" \
    && exec gcovr "$@" "${_write_coverage_counters}") \
    >/dev/null 2>"${_write_coverage_err}" || _write_coverage_status=$?
  # Only links: removing them leaves the checkout as it was.
  rm -rf -- "${_write_coverage_root}"
  [ "${_write_coverage_status}" -ne 0 ] || return 0
  cat -- "${_write_coverage_err}"
  return 1
}

#######################################
# Runs one program with what it prints kept, then prints that whole, under
# the run's lock, noting the program in the failed list when it failed.
#######################################
run_kept() {
  _run_kept_output="$(mktemp "${TESTDIR}/output.XXXXXX")"
  _run_kept_status=0
  run_one "$1" >"${_run_kept_output}" 2>&1 || _run_kept_status=$?
  {
    flock 9
    cat -- "${_run_kept_output}"
    if [ "${_run_kept_status}" -ne 0 ]; then
      printf '%s\n' "${1%.key}" >>"${TESTDIR}/failed"
      printf 'test program failed: %s\n' "${1%.key}"
    fi
  } 9>>"${TESTDIR}/print.lock"
  rm -f -- "${_run_kept_output}"
}

main() {
  if [ "${1:-}" = --one ]; then
    run_kept "$2"
    return 0
  fi
  script_log_start "$@"
  mkdir -p -- "${TESTDIR}"
  # A test that runs as another user opens its own folder to that user, as
  # it would under /tmp, so the folder above it must let anyone search it.
  chmod 0711 "${TESTDIR}"
  rm -f -- "${TESTDIR}/failed"
  : >"${TESTDIR}/alone"
  : >"${TESTDIR}/together"
  while IFS= read -r key; do
    name="${key%.key}"
    list=together
    case " ${RUN_ALONE:-} " in
      *" ${name#"${TEST_OBJ}"/} "*) list=alone ;;
      *) ;;
    esac
    printf '%s\n' "${key}" >>"${TESTDIR}/${list}"
  done
  xargs -r -P "${TEST_JOBS:-$(sh "${0%/*}/../lib/jobs-by-memory.sh" test)}" -I '{}' sh "$0" --one '{}' \
    <"${TESTDIR}/together"
  # The timed ones last, with none of the run's other programs beside them.
  while IFS= read -r key; do
    run_kept "${key}"
  done <"${TESTDIR}/alone"
  if [ -s "${TESTDIR}/failed" ]; then
    script_fail "$(wc -l <"${TESTDIR}/failed") test programs failed"
  fi
}

main "$@"
