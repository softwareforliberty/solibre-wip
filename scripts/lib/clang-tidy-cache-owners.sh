#!/bin/sh
#
# Task: keeps the shared clang-tidy cache's owner lists and trims it
#
# Keep the shared clang-tidy cache (shared-tidy-cache) from growing without
# end as checkouts come and go. Each checkout, its owner, lists the keys its
# last full lint used in owners/<owner>; while a full lint runs, it adds them
# to owners/<owner>.run.
#
# When:    whenever a script below needs it; never run alone by a person.
# How:     run (sh) in the shared instance.
# Used by: scripts/on-commit/3-lint/cxx-clang-tidy.bash (c++ lint),
#          scripts/on-worktree-removal/remove-instance-and-views.bash,
#          scripts/by-hand/prune-gone-checkout-instances.sh.
#
# Usage: clang-tidy-cache-owners.sh record <owner>
#        clang-tidy-cache-owners.sh add <owner>
#        clang-tidy-cache-owners.sh drop <owner>...
#        clang-tidy-cache-owners.sh keep <owner>...
#
# record ends a full lint: its running list becomes the owner's list. add
# ends a lint of the sources a change reaches: its running list joins the
# owner's list. drop
# removes the lists of the owners named, and keep those of every owner not
# named, printing "tidy-cache owner <owner>" for each; either then deletes
# every key that no list, running or not, holds. A key deleted is only a
# cache miss: the source is linted again. With DRY_RUN set to anything not
# empty, drop and keep only print. TIDY_CACHE names the cache (default
# /tidy-cache).
#
# Guides: languages/SH

set -eu

readonly USAGE='usage: clang-tidy-cache-owners.sh record <owner> | add <owner> | drop <owner>... | keep <owner>...'
readonly CACHE="${TIDY_CACHE:-/tidy-cache}"

usage() {
  printf '%s\n' "${USAGE}" >&2
  script_log_reason 'the arguments do not match the usage'
  exit 2
}

# Makes the running list of the owner given its list, sorted, once each, by
# a rename, so a reader never sees half of it.
record() {
  mkdir -p -- "${CACHE}/owners"
  _record_run="${CACHE}/owners/$1.run"
  _record_new="${CACHE}/owners/$1.new.$$"
  if [ -f "${_record_run}" ]; then
    LC_ALL=C sort -u -- "${_record_run}" >"${_record_new}"
  else
    : >"${_record_new}"
  fi
  mv -- "${_record_new}" "${CACHE}/owners/$1"
  rm -f -- "${_record_run}"
}

# Adds the running list of the owner given to its list, sorted, once each,
# by a rename: a lint of only the sources a change reaches
# (lint-test-caches R28) took the rest as clean from the list's keys, which
# it keeps.
add() {
  mkdir -p -- "${CACHE}/owners"
  _add_run="${CACHE}/owners/$1.run"
  _add_new="${CACHE}/owners/$1.new.$$"
  for _add_list in "${CACHE}/owners/$1" "${_add_run}"; do
    [ ! -f "${_add_list}" ] || cat -- "${_add_list}"
  done | LC_ALL=C sort -u >"${_add_new}"
  mv -- "${_add_new}" "${CACHE}/owners/$1"
  rm -f -- "${_add_run}"
}

# Prints and, unless DRY_RUN is set, removes the list of the owner given.
# Fails when it has none.
drop_one() {
  [ -f "${CACHE}/owners/$1" ] || return 1
  printf 'tidy-cache owner %s\n' "$1"
  [ -n "${DRY_RUN:-}" ] || rm -f -- "${CACHE}/owners/$1"
}

# Deletes every key no list holds, running lists included. The keys are the
# cache's files; its folders hold the lists (owners/) and ShellCheck's own
# cache (shellcheck/).
collect() {
  [ -z "${DRY_RUN:-}" ] || return 0
  _collect_held=$(mktemp)
  for _collect_list in "${CACHE}"/owners/*; do
    [ ! -f "${_collect_list}" ] || cat -- "${_collect_list}"
  done | LC_ALL=C sort -u >"${_collect_held}"
  for _collect_key in "${CACHE}"/*; do
    [ -f "${_collect_key}" ] || continue
    grep -qxF -- "${_collect_key##*/}" "${_collect_held}" \
      || rm -f -- "${_collect_key}"
  done
  rm -f -- "${_collect_held}"
}

# Drops the lists of the owners given, then collects if any had one.
drop() {
  _drop_any=false
  for _drop_owner; do
    if drop_one "${_drop_owner}"; then
      _drop_any=true
    fi
  done
  [ "${_drop_any}" = false ] || collect
}

# Drops the list of every owner not given, running lists aside.
keep() {
  _keep_names=" $* "
  for _keep_list in "${CACHE}"/owners/*; do
    [ -f "${_keep_list}" ] || continue
    _keep_owner=${_keep_list##*/}
    case "${_keep_owner}" in
      *.run | *.new.*) continue ;;
      *) ;;
    esac
    case "${_keep_names}" in
      *" ${_keep_owner} "*) ;;
      *) printf '%s\n' "${_keep_owner}" ;;
    esac
  done | LC_ALL=C sort | {
    _keep_dropped=''
    while IFS= read -r _keep_owner; do
      _keep_dropped="${_keep_dropped} ${_keep_owner}"
    done
    # shellcheck disable=SC2086 # Owner names hold no space.
    [ -z "${_keep_dropped}" ] || drop ${_keep_dropped}
  }
}

main() {
  [ "$#" -ge 1 ] || usage
  _main_command=$1
  shift
  case "${_main_command}" in
    record)
      [ "$#" -eq 1 ] || usage
      record "$1"
      ;;
    add)
      [ "$#" -eq 1 ] || usage
      add "$1"
      ;;
    drop)
      [ "$#" -ge 1 ] || usage
      drop "$@"
      ;;
    keep) keep "$@" ;;
    *) usage ;;
  esac
}

# shellcheck source=scripts/lib/script-log.sh
. "$(dirname -- "$0")/script-log.sh"
script_log_start "$@"
main "$@"
