#!/bin/sh
#
# Print the suffix that names a checkout's Docker images and volumes: nothing
# for the main checkout (a folder whose .git is a folder, or that has none),
# and "-<name>-<hash6>" for a linked git worktree (a folder whose .git is a
# file), so that checkouts working at the same time never share a name.
#
# <name> is the last component of the resolved path, lowercased, with each run
# of characters outside [a-z0-9] turned into one "-", cut to 20 characters.
# <hash6> is the CRC that cksum prints for the resolved path and a newline,
# modulo 2^24, as six hex digits.
#
# Usage: checkout-suffix.sh [path]

set -eu

readonly USAGE='usage: checkout-suffix.sh [path]'
readonly NAME_LENGTH=20
readonly HASH_MODULUS=16777216

main() {
  if [ "$#" -gt 1 ]; then
    printf '%s\n' "${USAGE}" >&2
    exit 2
  fi

  # A plain assignment, so that a path that can't be resolved stops the script.
  folder=$(cd -- "${1:-.}" && pwd -P)
  [ -f "${folder}/.git" ] || return 0

  export LC_ALL=C
  name=$(printf '%s' "${folder##*/}" | tr '[:upper:]' '[:lower:]' \
    | tr -cs 'a-z0-9' '-' | cut -c "1-${NAME_LENGTH}")
  crc=$(printf '%s\n' "${folder}" | cksum | cut -d' ' -f1)
  printf -- '-%s-%06x\n' "${name}" "$((crc % HASH_MODULUS))"
}

main "$@"
