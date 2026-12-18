#!/bin/sh
#
# Task: prints the suffix that names a checkout's Docker images and volumes
#
# Print the suffix that names a checkout's Docker images and volumes: nothing
# for the main checkout (a folder whose .git is a folder, or that has none),
# and "-<name>-<hash6>" for a linked git worktree (a folder whose .git is a
# file), so that checkouts working at the same time never share a name.
#
# When:    whenever a script below needs it; never run alone by a person.
# How:     run (sh), prints a value.
# Used by: scripts/on-commit/lib/run.bash (set_names), scripts/on-worktree-removal/remove-instance-and-views.bash, lib/docker-names.sh.
#
# <name> is the last component of the resolved path, lowercased, with each run
# of characters outside [a-z0-9] turned into one "-", cut to 20 characters.
# <hash6> is the CRC that cksum prints for the resolved path and a newline,
# modulo 2^24, as six hex digits.
#
# With --hash it prints <hash6> alone, for any folder, the main checkout's
# included, so the rule that hashes a path has this one owner (two-instances
# R2: the main checkout's Docker name is main-<hash6>).
#
# Usage: checkout-suffix.sh [--hash] [path]

set -eu

readonly USAGE='usage: checkout-suffix.sh [--hash] [path]'
readonly NAME_LENGTH=20
readonly HASH_MODULUS=16777216

# Prints the six hex digits of the CRC of a resolved path.
# Arguments:
#   The resolved path.
hash6() {
  _hash_crc=$(printf '%s\n' "$1" | cksum | cut -d' ' -f1)
  printf '%06x' "$((_hash_crc % HASH_MODULUS))"
}

main() {
  only_hash=''
  if [ "${1:-}" = --hash ]; then
    only_hash=1
    shift
  fi
  if [ "$#" -gt 1 ]; then
    printf '%s\n' "${USAGE}" >&2
    script_log_reason 'the arguments do not match the usage'
    exit 2
  fi

  # A plain assignment, so that a path that can't be resolved stops the script.
  folder=$(cd -- "${1:-.}" && pwd -P)
  if [ -n "${only_hash}" ]; then
    printf '%s\n' "$(hash6 "${folder}")"
    return 0
  fi
  [ -f "${folder}/.git" ] \
    || script_skip "${folder} is a main checkout, which has no suffix"

  export LC_ALL=C
  name=$(printf '%s' "${folder##*/}" | tr '[:upper:]' '[:lower:]' \
    | tr -cs 'a-z0-9' '-' | cut -c "1-${NAME_LENGTH}")
  printf -- '-%s-%s\n' "${name}" "$(hash6 "${folder}")"
}

# shellcheck source=scripts/lib/script-log.sh
. "$(dirname -- "$0")/script-log.sh"
script_log_start "$@"
main "$@"
