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
# A second key, the code key, holds each C or C++ file by its code, its
# comments out but those clang-tidy reads (tools/store/code_view.py), so it
# stays the same when only comments changed: a comment in a widely included
# header once had 246 sources linted again, 1,539 s (W102). The code key is
# made only when the key misses, as it reads every file the source includes.
# A clean lint keeps <code key>.code, its inputs' lines; a source clean
# before this record existed gets one at its next lint. When the key misses but the code
# key has a record, the source is compiled alone with its arguments, and
# when the compiler finds nothing in the changed files, which is what
# -Wdocumentation reads in a comment, the key is remembered as clean without
# a lint. Each changed file a compile found clean is marked (<mark>.doc),
# so the next source that reads it skips the compile. Both are kept as the
# keys are (TIDY_USED).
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
# CLANG_TIDY (default clang-tidy-23, record 0042), CLANG_CXX (default
# clang++-18, the compiler, which the lint's compile-alone check uses) and
# STORE_PYTHON (default /opt/solibre-python/bin/python). TIDY_SLOTS names
# the folder of job slots, and TIDY_JOBS how many, that clang-tidy waits for
# (scripts/lib/run-in-a-job-slot.sh); without TIDY_SLOTS it runs at once.
# It exits 75, having linted nothing, when the slot runner started no
# clang-tidy because the pool stopped (JOB_SLOT_STOP).
#
# Guides: languages/SH

set -eu

readonly CLANG_TIDY="${CLANG_TIDY:-clang-tidy-23}"
readonly CLANG_CXX="${CLANG_CXX:-clang++-18}"
readonly STORE_PYTHON="${STORE_PYTHON:-/opt/solibre-python/bin/python}"
readonly USAGE='usage: clang-tidy-with-cache.sh <source> [<compiler argument>]...'
readonly NEWLINE='
'
TAB="$(printf '\t')"
readonly TAB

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

# Prints the store's keys of the source's inputs, run in the top of the
# checkout, which is the root the store knows, with the store's options
# given before the command. Fails with the store's status.
store_inputs() {
  _si_options=''
  while [ "$1" != -- ]; do
    _si_options="${_si_options} $1"
    shift
  done
  shift
  # shellcheck disable=SC2086 # The options hold no space.
  "${STORE_PYTHON}" -m tools.store --store "${STORE}" inputs \
    --image "${SOLIBRE_IMAGE_ID}" --root "$(pwd)" ${_si_options} -- \
    "${CLANG_CXX}" -E -CC "$@" "${source_file}"
}

# Sets inputs to the key of the source's inputs from the store. Leaves it
# empty when there is none, saying why on stdout unless the store exited 3,
# which isn't an error.
find_inputs_key() {
  inputs=''
  status=0
  inputs="$(store_inputs -- "$@")" || status=$?
  [ "${status}" -ne 0 ] || return 0
  inputs=''
  if [ "${status}" -ne 3 ]; then
    printf 'tidy-cached: no inputs key for %s (store exit %s); %s\n' \
      "${source_file}" "${status}" 'keyed on the preprocessed text'
  fi
}

# Sets key to the hash of the source's inputs and its settings.
make_key() {
  inputs=''
  code_key=''
  if [ -n "${STORE:-}" ] && [ -n "${SOLIBRE_IMAGE_ID:-}" ]; then
    find_inputs_key "$@"
  fi
  store_keyed="${inputs}"
  if [ -z "${inputs}" ]; then
    inputs="$("${CLANG_CXX}" -E -CC "$@" "${source_file}" 2>&1 || true)"
  fi
  settings_file="$(mktemp)"
  settings_of "${source_file}" "$@" >"${settings_file}"
  key="$({
    printf '%s\n' "${inputs}"
    cat -- "${settings_file}"
  } | sha256sum | cut -d ' ' -f 1)"
}

# Sets code_key to the hash of the source's code inputs, each C or C++ file
# held by its code, its comments out (W102), and the same settings, and
# writes the inputs' lines to lines_file; leaves code_key empty when the
# store gave no inputs key. Only after the key missed: the code view reads
# every file the source includes, which on every source of a full lint
# made a cached run four times as long (81 s to 320 s, 2026-12-26).
make_code_key() {
  code_key=''
  [ -n "${store_keyed}" ] || return 0
  lines_file="$(mktemp)"
  keys="$(store_inputs --code "${lines_file}" -- "$@")" || return 0
  code_key="$({
    printf '%s\n' "${keys#*"${NEWLINE}"}"
    cat -- "${settings_file}"
  } | sha256sum | cut -d ' ' -f 1)"
}

# Prints the canonical path of each file the inputs' lines say changed since
# the clean lint whose lines are in the record given, once each.
changed_since() {
  grep -vxF -f "$1" -- "${lines_file}" | cut -f 2 | LC_ALL=C sort -u
}

# Succeeds when the compiler finds nothing in a comment of the files given,
# the changed files of a comment-only change: compiling the source alone,
# with its arguments, finds what -Wdocumentation and -Wcomment find. Only a
# diagnostic in one of those files counts; one elsewhere, as in a vendored
# header the lint's header filter leaves out, was there before. A file whose
# comments a compile with the same arguments already found clean is not
# compiled again: its mark is in the cache.
comments_clean() {
  changed="$1"
  shift
  marks=''
  unmarked=false
  # shellcheck disable=SC2086 # The canonical paths hold no space.
  for file in ${changed}; do
    mark="$({
      grep -F "${TAB}${file}${TAB}" -- "${lines_file}"
      printf '%s\n' "$@"
      "${CLANG_CXX}" --version 2>&1 || true
    } | sha256sum | cut -d ' ' -f 1).doc"
    marks="${marks} ${mark}"
    [ -e "${TIDY_CACHE}/${mark}" ] || unmarked=true
  done
  if [ "${unmarked}" = true ]; then
    found="$("${CLANG_CXX}" -fsyntax-only "$@" "${source_file}" 2>&1)" || true
    for file in $(printf '%s\n' "${found}" \
      | sed -nE 's/^([^ :]+):[0-9]+:[0-9]+: (warning|error): .*/\1/p' \
      | LC_ALL=C sort -u); do
      case " ${changed} " in
        *" $(realpath -m -- "${file}") "*) return 1 ;;
        *) ;;
      esac
    done
    for mark in ${marks}; do
      : >"${TIDY_CACHE}/${mark}"
    done
  fi
  for mark in ${marks}; do
    used "${mark}"
  done
}

# Succeeds when only comments changed since a clean lint of the same code
# (W102): the code key has a record, which holds that lint's inputs' lines,
# and the compiler finds nothing in the changed files' comments
# (comments_clean). The source's key is then remembered as clean, as a lint
# would have.
comments_only() {
  [ -n "${code_key}" ] && [ -f "${TIDY_CACHE}/${code_key}.code" ] || return 1
  changed="$(changed_since "${TIDY_CACHE}/${code_key}.code")"
  [ -n "${changed}" ] || return 1
  comments_clean "$(printf '%s\n' "${changed}" | tr '\n' ' ')" "$@" || return 1
  remember
  used "${key}"
  used "${code_key}.code"
  printf '%s\n' "${changed}" | sed 's|^.*/||' | paste -sd ' ' -
}

# Keeps the code key's record of a clean lint: its inputs' lines, written
# whole by rename, unless it has one.
remember_code() {
  [ -n "${code_key}" ] || return 0
  if [ ! -e "${TIDY_CACHE}/${code_key}.code" ]; then
    cp -- "${lines_file}" "${TIDY_CACHE}/${code_key}.code.new.$$"
    mv -- "${TIDY_CACHE}/${code_key}.code.new.$$" \
      "${TIDY_CACHE}/${code_key}.code"
  fi
  used "${code_key}.code"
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
  code_key=''
  if [ -n "${TIDY_CACHE:-}" ]; then
    make_key "$@"
    if [ -e "${TIDY_CACHE}/${key}" ]; then
      used "${key}"
      script_skip "${source_file} was clean before with the same inputs" \
        "(key ${key})"
    fi
    make_code_key "$@"
    if changed="$(comments_only "$@")"; then
      script_skip "${source_file} was clean before with the same code;" \
        "only comments changed, in ${changed} (key ${key})"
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
    remember_code
  fi
  # 75: the slot runner started no clang-tidy, as the pool stopped
  # (JOB_SLOT_STOP).
  [ "${status}" -ne 75 ] \
    || script_fail "${source_file} not linted: the lint stopped" 75
  [ "${status}" -eq 0 ] \
    || script_fail "clang-tidy found problems in ${source_file}" "${status}"
  return 0
}

# shellcheck source=scripts/lib/script-log.sh
. "$(dirname -- "$0")/script-log.sh"
script_log_start "$@"
main "$@"
