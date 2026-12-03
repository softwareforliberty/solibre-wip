#!/bin/sh
#
# Build an image tag from the checkout's Dockerfile, then remove the image the
# tag named before when nothing uses it any more (shared-store R7): when it has
# no other tag and no container, running or not, was made from it. Without
# this, every Dockerfile change leaves the old image behind, untagged.
# Docker's build cache is never pruned.
#
# Prints what docker build prints, with the options given, and ends with its
# status. A replaced image that can't be removed is reported on stderr and
# fails nothing.
#
# Usage: build-image.sh <tag> [<docker build option>...]
#
# Guides: languages/SH
# Test: tests/scripts/build_image.bats

set -eu

HERE=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
readonly HERE

# Prints the id of the image a tag names, or nothing when it names none.
image_id() {
  docker image inspect --format '{{.Id}}' "$1" 2>/dev/null || true
}

# Succeeds when the image of the given id may go: it has no tag and no
# container uses it.
is_unused() {
  _unused_tags=$(docker image inspect --format '{{len .RepoTags}}' "$1" \
    2>/dev/null) || return 1
  [ "${_unused_tags}" -eq 0 ] || return 1
  _unused_users=$(docker container ls --all --quiet --filter "ancestor=$1") \
    || return 1
  [ -z "${_unused_users}" ]
}

main() {
  [ "$#" -gt 0 ] || {
    printf 'usage: build-image.sh <tag> [<docker build option>...]\n' >&2
    exit 2
  }
  tag=$1
  shift
  old=$(image_id "${tag}")
  # No provenance record: BuildKit's gives each build a new image id, which
  # keys the test pass records (shared-store R26).
  docker build --provenance=false --tag "${tag}" "$@" "${HERE}/.."
  new=$(image_id "${tag}")
  [ -n "${old}" ] && [ "${old}" != "${new}" ] || return 0
  if is_unused "${old}"; then
    docker image rm "${old}" >/dev/null 2>&1 \
      || printf 'build-image: could not remove the replaced image %s\n' \
        "${old}" >&2
  fi
}

main "$@"
