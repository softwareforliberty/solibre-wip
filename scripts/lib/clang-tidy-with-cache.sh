#!/bin/sh
#
# Task: runs clang-tidy on one C++ source unless it was clean with these inputs
#
# Run clang-tidy on one C++ source, unless it was clean the last time with the
# same inputs (lint-test-caches R1). The key is a hash of everything
# clang-tidy's result depends on: the source's inputs key from the store
# (python -m tools.store inputs), which says by content what its preprocessing
# read and looked for and didn't find, so every header it includes counts, and
# so does a NOLINT or a documentation comment, but not a file's time or the
# folder the checkout is in; the compiler arguments, and the contents of any
# --config=<file> among them, whose warning flags preprocessing doesn't show;
# clang-tidy's version; and the configuration clang-tidy uses for the source.
# When STORE or SOLIBRE_IMAGE_ID is empty, or the store has no inputs key (it
# exits 3), the key is over the source after preprocessing, with its line
# markers and its comments (-CC); any other store failure says so on stdout
# and does the same. Only a clean run, one that exits 0 and prints no finding,
# is remembered, so a source with a finding is analysed every time. clang-tidy
# prints its findings on stdout; its count of the warnings it hid, on stderr,
# is passed through and doesn't count.
#
# When:    whenever a script below needs it; never run alone by a person.
# How:     run (sh) in the dev container, once per C++ source.
# Used by: the c++ lint, scripts/on-commit/3-lint/cxx-clang-tidy.bash, and by-hand clang-tidy runs
#          (scripts/by-hand/run-clang-tidy-on-files.sh).
#
# Usage: clang-tidy-with-cache.sh <source> [<compiler argument>]...
#
# TIDY_CACHE names the folder of remembered keys. When it is empty or unset,
# every source is analysed and nothing is remembered. TIDY_USED names the
# running list of a full lint's keys. STORE names the store and
# SOLIBRE_IMAGE_ID the image's id, for the inputs key. The tools are named by
# CLANG_TIDY (default clang-tidy-18), CLANG_CXX (default clang++-18) and
# STORE_PYTHON (default /opt/solibre-python/bin/python). TIDY_SLOTS names
# the folder of job slots, and TIDY_JOBS how many, that clang-tidy waits for
# (scripts/lib/run-in-a-job-slot.sh); without TIDY_SLOTS it runs at once.
#
# Guides: languages/SH

set -eu

readonly CLANG_TIDY="${CLANG_TIDY:-clang-tidy-18}"
readonly CLANG_CXX="${CLANG_CXX:-clang++-18}"
readonly STORE_PYTHON="${STORE_PYTHON:-/opt/solibre-python/bin/python}"
readonly USAGE='usage: clang-tidy-with-cache.sh <source> [<compiler argument>]...'

# Sets checks to what clang-tidy's --checks adds to .clang-tidy's for the
# source. For a test source it leaves out the Static Analyzer, which took up
# to three quarters of a large test's lint and found two problems in every
# kept gate log, neither in a test (W96), as the tests run under the
# sanitizers; and the magic numbers, as a test's literals are the values it
# expects, and 327 of 409 test files had switched the check off anyway.
# Nothing for any other source.
checks_for() {
  case "$1" in
    */tests/* | tests/*) checks='-clang-analyzer-*,-readability-magic-numbers' ;;
    *) checks='' ;;
  esac
}

# Prints what the key holds besides the source's inputs: the source's path,
# the arguments, the contents of any --config file among them, and
# clang-tidy's version and the configuration it uses for the source, with
# the source's checks.
settings_of() {
  source_file="$1"
  shift
  printf '%s\n' "${source_file}" "$@"
  for argument; do
    case "${argument}" in
      --config=*) cat -- "${argument#--config=}" 2>&1 || true ;;
      *) ;;
    esac
  done
  "${CLANG_TIDY}" --version 2>&1 || true
  "${CLANG_TIDY}" ${checks:+"--checks=${checks}"} --dump-config \
    "${source_file}" 2>&1 || true
}

# Sets inputs to the key of the source's inputs from the store, run in the top
# of the checkout, which is the root the store knows. Leaves it empty when
# there is none, saying why on stdout unless the store exited 3, which isn't
# an error.
find_inputs_key() {
  inputs=''
  status=0
  inputs="$("${STORE_PYTHON}" -m tools.store --store "${STORE}" inputs \
    --image "${SOLIBRE_IMAGE_ID}" --root "$(pwd)" -- \
    "${CLANG_CXX}" -E -CC "$@" "${source_file}")" || status=$?
  if [ "${status}" -eq 0 ]; then
    return 0
  fi
  inputs=''
  if [ "${status}" -ne 3 ]; then
    printf 'tidy-cached: no inputs key for %s (store exit %s); %s\n' \
      "${source_file}" "${status}" 'keyed on the preprocessed text'
  fi
}

# Sets key to the hash of the source's inputs and its settings.
make_key() {
  inputs=''
  if [ -n "${STORE:-}" ] && [ -n "${SOLIBRE_IMAGE_ID:-}" ]; then
    find_inputs_key "$@"
  fi
  if [ -z "${inputs}" ]; then
    inputs="$("${CLANG_CXX}" -E -CC "$@" "${source_file}" 2>&1 || true)"
  fi
  key="$({
    printf '%s\n' "${inputs}"
    settings_of "${source_file}" "$@"
  } | sha256sum | cut -d ' ' -f 1)"
}

# Adds the clean key given to the running list of a full lint, TIDY_USED,
# when there is one, so the key is kept while its owner uses it
# (shared-tidy-cache R2). A short line appended is written whole, so the
# lint's parallel runs can share the list.
used() {
  [ -z "${TIDY_USED:-}" ] || printf '%s\n' "$1" >>"${TIDY_USED}"
}

# Remembers the key as a clean result, written whole by rename (R6).
remember() {
  mkdir -p -- "${TIDY_CACHE}"
  : >"${TIDY_CACHE}/${key}.new.$$"
  mv -- "${TIDY_CACHE}/${key}.new.$$" "${TIDY_CACHE}/${key}"
}

main() {
  if [ "$#" -lt 1 ]; then
    printf '%s\n' "${USAGE}" >&2
    script_log_reason 'the arguments do not match the usage'
    exit 2
  fi
  source_file="$1"
  shift
  checks_for "${source_file}"
  key=''
  if [ -n "${TIDY_CACHE:-}" ]; then
    make_key "$@"
    if [ -e "${TIDY_CACHE}/${key}" ]; then
      used "${key}"
      script_skip "${source_file} was clean before with the same inputs" \
        "(key ${key})"
    fi
  fi
  status=0
  # Only clang-tidy itself waits for the TIDY_JOBS slots, when TIDY_SLOTS
  # names them; the key above, which preprocesses alone, runs as soon as the
  # pool starts it (W85). A slot holds a clang-tidy of up to 1.1 GB; one of a
  # render test, which peaks at up to 1.8 GB, holds two (W93).
  set -- "${CLANG_TIDY}" --quiet ${checks:+"--checks=${checks}"} \
    "${source_file}" -- "$@"
  if [ -n "${TIDY_SLOTS:-}" ]; then
    case "${source_file}" in
      */render/*) weight=2 ;;
      *) weight=1 ;;
    esac
    set -- sh "${0%/*}/run-in-a-job-slot.sh" "${TIDY_SLOTS}" \
      "${TIDY_JOBS:-1}" --weight "${weight}" "$@"
  fi
  output="$("$@")" || status=$?
  if [ -n "${output}" ]; then
    printf '%s\n' "${output}"
  fi
  if [ "${status}" -eq 0 ] && [ -z "${output}" ] && [ -n "${key}" ]; then
    remember
    used "${key}"
  fi
  [ "${status}" -eq 0 ] \
    || script_fail "clang-tidy found problems in ${source_file}" "${status}"
  return 0
}

# shellcheck source=scripts/lib/script-log.sh
. "$(dirname -- "$0")/script-log.sh"
script_log_start "$@"
main "$@"
