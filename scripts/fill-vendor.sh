#!/bin/sh
#
# Fill the vendor folders the store lacks (shared-store R11, R13, R47). A
# vendor folder is in the store once a fill has renamed its stage into place,
# so a folder another checkout has filled is never written again, and in a
# checkout whose folders are all in the store nothing is downloaded or
# written.
#
# Usage: fill-vendor.sh <image> [<package dir> <folder>]...
#
# One offline container of <image> mounts the store and the checkout and
# asks `store vendor missing` which of the folders it lacks; then one
# container with a network mounts the checkout and the store, and no vendor
# folder, and runs `make _vendor` for the missing ones, which fills each
# folder in a stage under the store's lock for it, so two fills of one folder
# at once both succeed. A fill that stops before the end publishes nothing,
# so the next fill starts from empty. Both containers go on every exit path.
#
# Guides: languages/SH
# Test: tests/scripts/fill_vendor.bats

set -eu

HERE=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
readonly HERE
readonly PYTHON='/opt/solibre-python/bin/python'
# Where every container mounts the store.
readonly STORE='/store'
readonly USAGE='usage: fill-vendor.sh <image> [<package dir> <folder>]...'

# shellcheck source=scripts/container-name.sh
. "${HERE}/container-name.sh"
# shellcheck source=scripts/cleanup.sh
. "${HERE}/cleanup.sh"

# Prints the folders, among the "<package dir> <folder>" lines in ${pairs},
# that the store lacks, as the offline container finds them.
list_missing() {
  _list_folders=$(printf '%s\n' "${pairs}" | cut -d' ' -f2)
  # The folders hold no space.
  # shellcheck disable=SC2086
  docker run --rm --network none \
    --name "$(container_name fill-vendor list '' "$$" "${suffix}")" \
    -v "${root}:/os:ro" -w /os -v myfoss-os-store:/store "${image}" \
    "${PYTHON}" -m tools.store --store "${STORE}" vendor missing ${_list_folders}
}

# Fills the folders in ${todo}, one a line, with one container that has a
# network, and the checkout and the store.
fill_missing() {
  _fill_names=
  while read -r _fill_dir _fill_folder; do
    if printf '%s\n' "${todo}" | grep -qxF -- "${_fill_folder}"; then
      _fill_names="${_fill_names} ${_fill_dir}=${_fill_folder}"
    fi
  done <<EOF
${pairs}
EOF
  docker run --rm \
    --name "$(container_name fill-vendor fill '' "$$" "${suffix}")" \
    -v "${root}:/os" -w /os -v myfoss-os-store:/store "${image}" \
    make -C /os _vendor VENDOR_FILL="${_fill_names# }"
}

main() {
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
  todo=$(list_missing)
  [ -n "${todo}" ] || return 0
  fill_missing
}

main "$@"
