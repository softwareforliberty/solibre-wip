#!/bin/sh
#
# Name and mount the store's vendor folders (shared-store R10, R48): the one
# place that forms a vendor folder's name and spells a Subpath mount of the
# store, so a checkout and every script that mounts, fills, checks or prunes
# a vendor folder agree on both. A vendor package's sources at one pin are
# one folder of the store's volume:
#
#   vendor/<pkg>@<VERSION>-<hash>
#
# where <pkg> is the last part of the package dir (such as org.kernel.linux),
# <VERSION> is the VERSION= line of its get.sh, and <hash> is the first 12
# hex digits of the SHA-256 of that get.sh. Every checkout whose get.sh is
# the same uses the same folder.
#
# Usage: vendor-folders.sh <package dir>...
#        vendor-folders.sh --mounts <package dir>...
#        vendor-folders.sh --tidy-cache
#
# The first form prints "<package dir> <folder>" for each package dir, which
# is a folder holding a get.sh: relative to the current folder, or the path
# of another worktree's. The second prints, for each, "--mount" and the
# read-only Subpath mount of its folder at /os/<package dir>/src, one a
# line, which $(shell ...) joins into words. The third prints "--mount" and
# the writable Subpath mount of the store's tidy-cache/ at /tidy-cache.
#
# Guides: languages/SH
# Test: tests/scripts/vendor_folders.bats

set -eu

readonly STORE='myfoss-os-store'
readonly USAGE='usage: vendor-folders.sh <package dir>... | --mounts <package dir>... | --tidy-cache'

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

# Prints the folder's name for a package dir, or says why it can't on stderr
# and fails.
folder_name() {
  _name_get="$1/get.sh"
  if [ ! -f "${_name_get}" ]; then
    printf 'vendor-folders: no get.sh in %s\n' "$1" >&2
    return 1
  fi
  _name_version=$(pinned_version "${_name_get}")
  if [ -z "${_name_version}" ]; then
    printf 'vendor-folders: no VERSION= line in %s\n' "${_name_get}" >&2
    return 1
  fi
  printf '%s@%s-%s\n' "${1##*/}" "${_name_version}" "$(hash12 "${_name_get}")"
}

# Prints "<package dir> <folder>" for each package dir.
print_names() {
  for _names_dir in "$@"; do
    _names_folder=$(folder_name "${_names_dir}") || exit 1
    printf '%s %s\n' "${_names_dir}" "${_names_folder}"
  done
}

# Prints the read-only mount of each package dir's folder.
print_mounts() {
  for _mounts_dir in "$@"; do
    _mounts_folder=$(folder_name "${_mounts_dir}") || exit 1
    printf '%s\n' --mount
    printf 'type=volume,src=%s,dst=/os/%s/src,volume-subpath=vendor/%s,readonly\n' \
      "${STORE}" "${_mounts_dir}" "${_mounts_folder}"
  done
}

main() {
  if [ "$#" -eq 0 ]; then
    printf '%s\n' "${USAGE}" >&2
    exit 2
  fi
  case "$1" in
    --tidy-cache)
      printf '%s\n' --mount
      printf 'type=volume,src=%s,dst=/tidy-cache,volume-subpath=tidy-cache\n' \
        "${STORE}"
      ;;
    --mounts)
      shift
      if [ "$#" -eq 0 ]; then
        printf '%s\n' "${USAGE}" >&2
        exit 2
      fi
      print_mounts "$@"
      ;;
    *) print_names "$@" ;;
  esac
}

main "$@"
