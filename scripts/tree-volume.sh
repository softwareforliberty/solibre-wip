#!/bin/sh
#
# Make a gate copy's tree volume (shared-store R30): a Docker volume that reads
# its checkout's work volume and keeps every write in the copy's run volume, so
# a gate run on staged content never changes the checkout's work volume.
#
# Usage: tree-volume.sh <image> <work volume> <run volume> <tree volume>
#
# The work volume is made when it is missing. The run volume is made, and one
# offline container of <image> makes its upper/ and work/ folders. The tree
# volume is an overlay of the `local` driver over the two volumes' Mountpoints:
# the work volume as the lower layer, the run volume's folders as the upper
# layer and the overlay's work folder. A container that mounts it reads the
# checkout's files and writes into the run volume.
#
# The caller registers the run volume and then the tree volume with Cleanup
# before it calls this, so the tree volume goes first and a failure here
# leaves nothing. The container started here goes on every exit path. On a
# failure the script says Docker's message on stderr and exits 1; with the
# wrong arguments it prints the usage line and exits 2.
#
# Guides: languages/SH
# Test: tests/scripts/check_copy_tree.bats

set -eu

HERE=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
readonly HERE
readonly USAGE='usage: tree-volume.sh <image> <work volume> <run volume> <tree volume>'

# shellcheck source=scripts/container-name.sh
. "${HERE}/container-name.sh"
# shellcheck source=scripts/cleanup.sh
. "${HERE}/cleanup.sh"

# Makes the run volume's two folders with one offline container of the image.
make_folders() {
  docker run --rm --network none \
    --name "$(container_name tree-volume folders '' "$$" "${suffix}")" \
    -v "${run}:/run" "${image}" mkdir /run/upper /run/work
}

# Prints a volume's Mountpoint on Docker's host.
mountpoint_of() {
  docker volume inspect --format '{{.Mountpoint}}' "$1"
}

main() {
  if [ "$#" -ne 4 ]; then
    printf '%s\n' "${USAGE}" >&2
    exit 2
  fi
  image=$1
  work=$2
  run=$3
  tree=$4
  suffix=$(sh "${HERE}/checkout-suffix.sh" "${HERE}/..") || exit 1
  cleanup_init "${suffix}"
  if ! docker volume inspect "${work}" >/dev/null 2>&1; then
    docker volume create "${work}" >/dev/null || exit 1
  fi
  docker volume create "${run}" >/dev/null || exit 1
  make_folders || exit 1
  lower=$(mountpoint_of "${work}") || exit 1
  upper=$(mountpoint_of "${run}") || exit 1
  docker volume create --driver local --opt type=overlay --opt device=overlay \
    --opt "o=lowerdir=${lower},upperdir=${upper}/upper,workdir=${upper}/work" \
    "${tree}" >/dev/null || exit 1
}

main "$@"
