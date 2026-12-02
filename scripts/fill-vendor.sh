#!/bin/sh
#
# Fill the vendor volumes that aren't sealed yet (shared-store R11, R13). A
# vendor volume is sealed once its .get-version equals its pin, the VERSION=
# of its get.sh, so a volume another checkout has filled is never written
# again, and in a checkout whose volumes are all sealed nothing is downloaded
# or written.
#
# Usage: fill-vendor.sh <image> [<package dir> <volume>]...
#        fill-vendor.sh --unsealed <package dir>...
#
# The first form runs on the host. One offline container of <image> mounts
# every volume read-only and lists the unsealed ones with the second form;
# then one container with a network mounts only those writable, and the
# store, and runs `make _vendor` for them, which runs each get.sh under the
# store's lock for its volume, so two fills of one volume at once both
# succeed. A fill that stops before the end leaves no stamp, which
# fetch-release.sh writes last, so the next fill starts from empty. Both
# containers go on every exit path.
#
# The second form runs in the container, with each volume mounted at
# <package dir>/src, and prints each package dir whose stamp isn't its pin.
#
# Guides: languages/SH
# Test: tests/scripts/fill_vendor.bats

set -eu

HERE=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
readonly HERE
readonly STAMP='.get-version'
readonly USAGE='usage: fill-vendor.sh <image> [<package dir> <volume>]...'

# shellcheck source=scripts/container-name.sh
. "${HERE}/container-name.sh"
# shellcheck source=scripts/cleanup.sh
. "${HERE}/cleanup.sh"

# Prints the value of the one VERSION= line of a get.sh, or nothing.
pinned_version() {
  sed -n 's/^VERSION=\([A-Za-z0-9._-][A-Za-z0-9._-]*\)$/\1/p' "$1/get.sh"
}

# The container's half: prints each package dir whose stamp isn't its pin.
unsealed() {
  for _unsealed_dir in "$@"; do
    _unsealed_pin=$(pinned_version "${_unsealed_dir}")
    _unsealed_stamp=
    if [ -f "${_unsealed_dir}/src/${STAMP}" ]; then
      _unsealed_stamp=$(cat "${_unsealed_dir}/src/${STAMP}")
    fi
    if [ -z "${_unsealed_pin}" ] \
      || [ "${_unsealed_stamp}" != "${_unsealed_pin}" ]; then
      printf '%s\n' "${_unsealed_dir}"
    fi
  done
}

# Prints the package dirs, among the "<package dir> <volume>" lines in
# ${pairs}, that the offline container finds unsealed.
list_unsealed() {
  _list_dirs=
  set --
  while read -r _list_dir _list_volume; do
    set -- "$@" -v "${_list_volume}:/os/${_list_dir}/src:ro"
    _list_dirs="${_list_dirs} ${_list_dir}"
  done <<EOF
${pairs}
EOF
  # The dirs hold no space.
  # shellcheck disable=SC2086
  docker run --rm --network none \
    --name "$(container_name fill-vendor list '' "$$" "${suffix}")" \
    -v "${root}:/os:ro" -w /os "$@" "${image}" \
    sh scripts/fill-vendor.sh --unsealed ${_list_dirs}
}

# Fills the package dirs in ${todo}, one a line, with one container that
# mounts their volumes writable, and the store.
fill_unsealed() {
  _fill_names=
  set --
  while read -r _fill_dir _fill_volume; do
    if printf '%s\n' "${todo}" | grep -qxF -- "${_fill_dir}"; then
      set -- "$@" -v "${_fill_volume}:/os/${_fill_dir}/src"
      _fill_names="${_fill_names} ${_fill_dir}=${_fill_volume}"
    fi
  done <<EOF
${pairs}
EOF
  docker run --rm \
    --name "$(container_name fill-vendor fill '' "$$" "${suffix}")" \
    -v "${root}:/os" -w /os -v myfoss-os-store:/store "$@" "${image}" \
    make -C /os _vendor VENDOR_FILL="${_fill_names# }"
}

main() {
  if [ "${1:-}" = '--unsealed' ]; then
    shift
    unsealed "$@"
    return 0
  fi
  if [ "$#" -lt 1 ] || [ $((($# - 1) % 2)) -ne 0 ]; then
    printf '%s\n' "${USAGE}" >&2
    exit 2
  fi
  image=$1
  shift
  [ "$#" -gt 0 ] || return 0
  root=$(CDPATH='' cd -- "${HERE}/.." && pwd)
  suffix=$(sh "${HERE}/checkout-suffix.sh" "${root}") || exit 1
  cleanup_init "${suffix}"
  pairs=$(
    while [ "$#" -gt 0 ]; do
      printf '%s %s\n' "$1" "$2"
      shift 2
    done
  )
  todo=$(list_unsealed)
  [ -n "${todo}" ] || return 0
  fill_unsealed
}

main "$@"
