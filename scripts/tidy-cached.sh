#!/bin/sh
#
# Run clang-tidy on one C++ source, unless it was clean the last time with the
# same key (gate-speed R2). The key is a hash of everything clang-tidy's result
# depends on: the source after preprocessing, with its line markers and its
# comments (-CC), so every header it includes counts, and so does a NOLINT or
# a documentation comment; the compiler arguments, and the contents of any
# --config=<file> among them, whose warning flags preprocessing doesn't show;
# clang-tidy's version; and the configuration clang-tidy uses for the source.
# Only a clean run, one that exits 0 and prints no finding, is remembered, so a
# source with a finding is analysed every time. clang-tidy prints its findings
# on stdout; its count of the warnings it hid, on stderr, is passed through
# and doesn't count.
#
# Preprocessing every source just to find its key takes about a minute, so a
# clean result also records, under a key of everything but the files (the
# source's path, the arguments, any --config file, and clang-tidy's version and
# configuration), the size and modification time of every file the
# preprocessor's line markers named. While each of those is the same, the
# source is clean without preprocessing it; when any differs, or is gone, the
# full key decides, as before.
#
# Usage: tidy-cached.sh <source> [<compiler argument>]...
#
# TIDY_CACHE names the folder of remembered keys. When it is empty or unset,
# every source is analysed, as in a full run, and nothing is remembered.
# TIDY_READ=0 analyses every source but still remembers the clean ones. The
# tools are named by CLANG_TIDY (default clang-tidy-18) and CLANG_CXX (default
# clang++-18).
#
# Guides: languages/SH
# Test: tests/scripts/tidy_cached.bats

set -eu

readonly CLANG_TIDY="${CLANG_TIDY:-clang-tidy-18}"
readonly CLANG_CXX="${CLANG_CXX:-clang++-18}"
readonly USAGE='usage: tidy-cached.sh <source> [<compiler argument>]...'

# Prints what the key holds besides the preprocessed source: the source's
# path, the arguments, the contents of any --config file among them, and
# clang-tidy's version and the configuration it uses for the source.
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
  "${CLANG_TIDY}" --dump-config "${source_file}" 2>&1 || true
}

# Prints the size, modification time and path of each file the preprocessed
# source in the given file names in its line markers, sorted.
files_of() {
  sed -n 's/^# [0-9][0-9]* "\([^<"][^"]*\)".*/\1/p' "$1" | LC_ALL=C sort -u \
    | while IFS= read -r file; do
      stat -c '%s %.9Y %n' -- "${file}" 2>/dev/null || printf 'gone %s\n' "${file}"
    done
}

# Succeeds when the record names a clean key and its files are as recorded.
still_clean() {
  [ -f "$1" ] || return 1
  [ -e "${TIDY_CACHE}/$(head -n 1 -- "$1")" ] || return 1
  tail -n +2 -- "$1" | while IFS= read -r line; do
    file="${line#* * }"
    [ "$(stat -c '%s %.9Y %n' -- "${file}" 2>/dev/null)" = "${line}" ] || exit 1
  done
}

# Records the clean key with the files its preprocessed source came from.
remember() {
  mkdir -p -- "${TIDY_CACHE}/files"
  {
    printf '%s\n' "${key}"
    files_of "${preprocessed}"
  } >"${record}.new.$$" && mv -- "${record}.new.$$" "${record}"
}

# Adds the clean key given to the running list of a full lint, TIDY_USED,
# when there is one, so the key is kept while its owner uses it
# (shared-tidy-cache R2). A short line appended is written whole, so the
# lint's parallel runs can share the list.
used() {
  [ -z "${TIDY_USED:-}" ] || printf '%s\n' "$1" >>"${TIDY_USED}"
}

main() {
  if [ "$#" -lt 1 ]; then
    printf '%s\n' "${USAGE}" >&2
    exit 2
  fi
  source_file="$1"
  shift
  key=''
  if [ -n "${TIDY_CACHE:-}" ]; then
    settings="$(settings_of "${source_file}" "$@" | sha256sum | cut -d ' ' -f 1)"
    record="${TIDY_CACHE}/files/${settings}"
    if [ "${TIDY_READ:-1}" != 0 ] && still_clean "${record}"; then
      used "$(head -n 1 -- "${record}")"
      return 0
    fi
    preprocessed="$(mktemp)"
    trap 'rm -f -- "${preprocessed}"' EXIT
    "${CLANG_CXX}" -E -CC "$@" "${source_file}" >"${preprocessed}" 2>&1 || true
    key="$({
      cat -- "${preprocessed}"
      settings_of "${source_file}" "$@"
    } | sha256sum | cut -d ' ' -f 1)"
    if [ "${TIDY_READ:-1}" != 0 ] && [ -e "${TIDY_CACHE}/${key}" ]; then
      remember
      used "${key}"
      return 0
    fi
  fi
  status=0
  output="$("${CLANG_TIDY}" --quiet "${source_file}" -- "$@")" || status=$?
  if [ -n "${output}" ]; then
    printf '%s\n' "${output}"
  fi
  if [ "${status}" -eq 0 ] && [ -z "${output}" ] && [ -n "${key}" ]; then
    mkdir -p -- "${TIDY_CACHE}"
    : >"${TIDY_CACHE}/${key}"
    remember
    used "${key}"
  fi
  return "${status}"
}

main "$@"
