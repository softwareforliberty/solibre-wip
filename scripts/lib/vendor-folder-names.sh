#!/bin/sh
#
# Task: prints the store's vendor folder names
#
# Name the vendor folders of the store (shared-store R10; two-instances R11):
# the one place that forms a vendor folder's name, so a checkout and every
# script that fills, checks or prunes a vendor folder agree on it. Instance
# gives each step its folders. A vendor package's sources at one pin are one
# folder of the store:
#
# When:    whenever a script below needs it; never run alone by a person.
# How:     run (sh), prints names.
# Used by: lib/instance/internal/vendor.bash (every step that mounts vendor
#          folders), scripts/by-hand/prune-gone-checkout-instances.sh.
#
#   vendor/<pkg>@<VERSION>-<hash>
#
# where <pkg> is the last part of the package dir (such as org.kernel.linux),
# <VERSION> is the VERSION= line of its get.sh, and <hash> is the first 12
# hex digits of the SHA-256 of that get.sh. Every checkout whose get.sh is
# the same uses the same folder.
#
# Usage: vendor-folder-names.sh <package dir>...
#
# Prints "<package dir> <folder>" for each package dir, which is a folder
# holding a get.sh: relative to the current folder, or the path of another
# worktree's.
#
# Guides: languages/SH

set -eu

readonly USAGE='usage: vendor-folder-names.sh <package dir>...'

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

main() {
  if [ "$#" -eq 0 ]; then
    printf '%s\n' "${USAGE}" >&2
    script_log_reason 'the arguments do not match the usage'
    exit 2
  fi
  print_names "$@"
}

# shellcheck source=scripts/lib/script-log.sh
. "$(dirname -- "$0")/script-log.sh"
script_log_start "$@"
main "$@"
