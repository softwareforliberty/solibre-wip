#!/bin/sh
#
# Refuse to start a build when a disk is nearly full (shared-store R1, R2):
# the host disk that holds the checkout, and Docker's disk. Run it before
# anything else that starts a container. Prints the Refusal on stderr and
# exits 1 when either has less free space than the floor, in whole GB.
#
# The floor is 60 GB. SOLIBRE_DISK_FLOOR_GB, in the environment, sets it in
# whole GB, and 0 turns the check off. Any other value exits 2.
#
# Docker's disk is measured, in a throwaway container of the image with no
# network, only when the image is given and exists.
#
# Usage: disk-floor.sh [<image>]
#
# Guides: languages/SH
# Test: tests/scripts/disk_floor.bats

set -eu

HERE=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
readonly HERE
readonly DEFAULT_FLOOR_GB=60
readonly KB_PER_GB=1048576

# shellcheck source=scripts/container-name.sh
. "${HERE}/container-name.sh"
# shellcheck source=scripts/cleanup.sh
. "${HERE}/cleanup.sh"

# Prints the floor in whole GB, or prints R2's message on stderr and fails.
floor_gb() {
  _floor_value=${SOLIBRE_DISK_FLOOR_GB-${DEFAULT_FLOOR_GB}}
  case "${_floor_value}" in
    '' | *[!0-9]*)
      printf "disk floor: SOLIBRE_DISK_FLOOR_GB must be a whole number of GB, not '%s'\n" \
        "${_floor_value}" >&2
      return 1
      ;;
    *) printf '%s\n' "${_floor_value}" ;;
  esac
}

# Prints the free space, in whole GB rounded down, that the df output on stdin
# reports for its one file system.
free_gb() {
  awk -v kb="${KB_PER_GB}" 'NR == 2 { printf "%d\n", $4 / kb }'
}

# Prints the free GB of the disk holding the checkout.
host_free_gb() {
  df -Pk -- "${HERE}/.." | free_gb
}

# Prints the free GB of Docker's disk: the root of a container of the image.
docker_free_gb() {
  _docker_name=$(container_name disk-floor '' '' "$$" "${suffix}")
  docker run --rm --network none --name "${_docker_name}" "$1" df -Pk / \
    | free_gb
}

# Prints the Refusal for a place, its free GB and the floor, and exits 1.
refuse() {
  printf 'disk floor: %s GB free on %s, under the floor of %s GB; ' \
    "$2" "$1" "$3" >&2
  printf 'free some with make prune-checkouts or make trim-store, ' >&2
  printf 'or set SOLIBRE_DISK_FLOOR_GB\n' >&2
  exit 1
}

main() {
  floor=$(floor_gb) || exit 2
  [ "${floor}" -gt 0 ] || return 0
  free=$(host_free_gb)
  [ "${free}" -ge "${floor}" ] || refuse 'the host disk' "${free}" "${floor}"
  [ "$#" -gt 0 ] || return 0
  docker image inspect "$1" >/dev/null 2>&1 || return 0
  suffix=$(sh "${HERE}/checkout-suffix.sh" "${HERE}/..") || exit 1
  # The container the measure starts goes on every exit.
  cleanup_init "${suffix}"
  if ! free=$(docker_free_gb "$1"); then
    printf "disk floor: could not measure Docker's disk\n" >&2
    exit 1
  fi
  [ "${free}" -ge "${floor}" ] || refuse "Docker's disk" "${free}" "${floor}"
}

main "$@"
