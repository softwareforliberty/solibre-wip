#!/bin/sh
#
# Name the vendor volumes (shared-store R10): the one place that forms a
# vendor volume's name, so a checkout and every script that mounts, fills,
# checks or prunes a vendor volume agree on it. A vendor package's sources
# have one volume per pin:
#
#   myfoss-os-vendor-<group>-<pkg>-<VERSION>-<hash>
#
# where <group>-<pkg> is the package dir below vendor/ with "-" for "/",
# <VERSION> is the VERSION= line of its get.sh, and <hash> is the first 12
# hex digits of the SHA-256 of that get.sh. Every checkout whose get.sh is
# the same uses the same volume.
#
# Usage: vendor-volumes.sh <package dir>...
#        vendor-volumes.sh --prefix
#
# The first form prints "<package dir> <volume>" for each package dir, which
# is a folder holding a get.sh, relative to the current folder. The second
# prints the start of every vendor volume's name.
#
# Guides: languages/SH
# Test: tests/scripts/vendor_volumes.bats

set -eu

readonly PREFIX='myfoss-os-vendor-'
readonly USAGE='usage: vendor-volumes.sh <package dir>... | --prefix'

# Prints the first 12 hex digits of the SHA-256 of a file.
hash12() {
  if command -v sha256sum >/dev/null 2>&1; then
    sha256sum -- "$1" | cut -c1-12
  else
    shasum -a 256 -- "$1" | cut -c1-12
  fi
}

# Prints the value of the one VERSION=<letters, digits, dots, dashes,
# underscores> line of a get.sh, or nothing.
pinned_version() {
  sed -n 's/^VERSION=\([A-Za-z0-9._-][A-Za-z0-9._-]*\)$/\1/p' "$1"
}

# Prints the volume's name for a package dir, or says why it can't on stderr
# and fails.
volume_name() {
  _name_get="$1/get.sh"
  if [ ! -f "${_name_get}" ]; then
    printf 'vendor-volumes: no get.sh in %s\n' "$1" >&2
    return 1
  fi
  _name_version=$(pinned_version "${_name_get}")
  if [ -z "${_name_version}" ]; then
    printf 'vendor-volumes: no VERSION= line in %s\n' "${_name_get}" >&2
    return 1
  fi
  _name_package=$(printf '%s' "$1" | tr / -)
  printf '%s%s-%s-%s\n' "${PREFIX}" "${_name_package#vendor-}" \
    "${_name_version}" "$(hash12 "${_name_get}")"
}

main() {
  if [ "$#" -eq 0 ]; then
    printf '%s\n' "${USAGE}" >&2
    exit 2
  fi
  if [ "$1" = '--prefix' ]; then
    printf '%s\n' "${PREFIX}"
    return 0
  fi
  for _main_dir in "$@"; do
    _main_volume=$(volume_name "${_main_dir}") || exit 1
    printf '%s %s\n' "${_main_dir}" "${_main_volume}"
  done
}

main "$@"
