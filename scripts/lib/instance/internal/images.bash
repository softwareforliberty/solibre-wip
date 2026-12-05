# shellcheck shell=bash
#
# The dev images and the amd64 root file system (two-instances design, flows 1
# and 9): the collection of the dev images no container uses, with their amd64
# images and the root file systems in the store, and the publishing of an
# amd64 image's root file system into the store.
#
# Guides: languages/BASH

# Drops the root file system of an image's hash from the store, in the shared
# instance, and says on stderr when it can't.
# Arguments:
#   The hash.
_instance::drop_rootfs() {
  _instance::store --writer rootfs drop "$1" >/dev/null \
    || printf 'cleanup: could not remove amd64/%s/\n' "$1" >&2
}

#######################################
# Removes each dev image no container uses, with its amd64 image and its root
# file system in the store (R6, R38), and each amd64 image whose dev image no
# container uses, even when no dev image of its hash is left (audit-fixes R8).
# Runs under the `image` hold, after a build, once the container made from the
# image the run needs exists. A removal that fails prints shared-store R6's
# line and changes no status.
#######################################
_instance::collect_images() {
  local used tag hash
  if ! used="$(docker container ls --all --format '{{.Image}}')"; then
    printf 'cleanup: could not remove the dev images\n' >&2
    return 0
  fi
  # Each hash a dev image or an amd64 image has, once: an amd64 image can
  # outlive its dev image (audit-fixes R8).
  while read -r hash; do
    [[ -n "${hash}" ]] || continue
    ! grep -qxF -- "$(dev_image "${hash}")" <<<"${used}" || continue
    for tag in "$(dev_image "${hash}")" "$(amd64_image "${hash}")"; do
      if _instance::image_exists "${tag}"; then
        _instance::remove_image "${tag}"
      fi
    done
    _instance::drop_rootfs "${hash}"
  done < <(
    {
      docker image ls --format '{{.Repository}}:{{.Tag}}' \
        --filter "reference=$(dev_image '*')"
      docker image ls --format '{{.Repository}}:{{.Tag}}' \
        --filter "reference=$(amd64_image '*')"
    } | sed -e 's/.*://' | sort -u
  )
}

# Streams the image builder's root file system into a stage of the Store, and
# commits it only when both ends of the pipe succeeded, else abandons it.
# Arguments:
#   The hash.
# Returns:
#   1 when either end failed.
_instance::rootfs_stage() {
  local hash="$1"
  local -
  set -o pipefail
  if _instance::build_image --amd64-rootfs \
    | _instance::store --writer --stdin rootfs stage "${hash}" \
    && _instance::store --writer rootfs commit "${hash}"; then
    return 0
  fi
  _instance::store --writer rootfs abandon "${hash}" || true
  return 1
}

#######################################
# Publishes the root file system of the amd64 image of a hash into the store at
# amd64/<h>/, once per hash, under the machine's `image` hold (flow 9): unless
# the store has it, it is built and staged, and committed only when whole.
# Arguments:
#   The hash.
# Returns:
#   1 when it could not be published; 2 for a bad hash.
#######################################
instance::publish_rootfs() {
  local hash="${1:-}" has=0 status=0
  if [[ ! "${hash}" =~ ^[0-9a-f]{12}$ ]]; then
    instance::err 'publish_rootfs: no image hash'
    return 2
  fi
  _instance::use_shared || return 1
  _instance::hold image exclusive 'the dev images' || return 1
  _instance::store rootfs has "${hash}" >/dev/null || has=$?
  case "${has}" in
    0) ;;
    1) _instance::rootfs_stage "${hash}" || status=1 ;;
    *) status=1 ;;
  esac
  _instance::unhold image exclusive
  return "${status}"
}
