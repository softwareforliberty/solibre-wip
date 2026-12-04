# shellcheck shell=bash
# shellcheck disable=SC2034 # The globals are read by instance.bash.
#
# The shared instance (flow 2, R1): one container on the dev image of master's
# head, with the default network and the store as its only mount, which fetches
# and builds what every checkout shares. This file ensures it; what runs in it
# comes later.
#
# Guides: languages/BASH

# The image tag the shared instance is to run, the options its build takes
# (--master for master's), and whether a container that runs another image is
# replaced. _instance::shared_wanted sets them.
_INSTANCE_SHARED_TAG=''
declare -a _INSTANCE_SHARED_FLAGS=()
_INSTANCE_SHARED_REPLACE=yes
# Whether this run has said that master's image predates instances.
_INSTANCE_PREDATES_SAID=''

# Prints the full hash of master's head, or nothing when there is no master.
# No setting points it at another commit (R1).
_instance::master_commit() {
  git -C "${INSTANCE_ROOT:?}" rev-parse --verify --quiet 'master^{commit}' || true
}

# Succeeds when master's head has the files of the sandbox labels, the inputs
# of the capabilities and seccomp labels (R6). Only while master predates the
# task does it lack them.
_instance::master_has_labels() {
  git -C "${INSTANCE_ROOT:?}" cat-file -e master:docker/instance/capabilities \
    2>/dev/null \
    && git -C "${INSTANCE_ROOT}" cat-file -e master:docker/instance/seccomp.json \
      2>/dev/null
}

#######################################
# Settles which image the shared instance runs (R1, flow 2): master head's;
# the tree's own when there is no master, which then never replaces a shared
# container that exists; or, when master predates instances (R1's exception),
# the tree's own, said once a run, and replaced when it differs (R4).
# Globals:
#   _INSTANCE_SHARED_TAG, _INSTANCE_SHARED_FLAGS, _INSTANCE_SHARED_REPLACE
#   (set)
# Returns:
#   1 when the image builder can't name the tag.
#######################################
_instance::shared_wanted() {
  _INSTANCE_SHARED_FLAGS=(--quiet)
  _INSTANCE_SHARED_REPLACE=yes
  if [[ -z "$(_instance::master_commit)" ]]; then
    _INSTANCE_SHARED_REPLACE=no
    _INSTANCE_SHARED_TAG="$(_instance::build_image --print-tag)" || return 1
  elif ! _instance::master_has_labels; then
    _INSTANCE_SHARED_TAG="$(_instance::build_image --print-tag)" || return 1
    if [[ -z "${_INSTANCE_PREDATES_SAID}" ]]; then
      printf "shared instance: master's image predates instances; using %s\n" \
        "${_INSTANCE_SHARED_TAG}" >&2
      _INSTANCE_PREDATES_SAID=1
    fi
  else
    _INSTANCE_SHARED_FLAGS=(--master --quiet)
    _INSTANCE_SHARED_TAG="$(_instance::build_image --master --print-tag)" \
      || return 1
  fi
}

# The shared profile's functions, which _instance::make_container calls.

# Makes the store's volume when it is missing (R3).
_instance::shared_prepare() {
  _instance::volume_exists "${STORE_VOLUME}" && return 0
  _instance::create_volume "${STORE_VOLUME}"
}

# Builds the image settled on, from master or from the tree.
_instance::shared_build() {
  _instance::build_image "${_INSTANCE_SHARED_FLAGS[@]}"
}

# Runs the container's first setup, which gives it no checkout to mount.
_instance::shared_init() {
  docker exec "${SHARED_CONTAINER}" "${_INSTANCE_SANDBOX}" init --shared
}

# Nothing comes before the shared container is made, and nothing after.
_instance::shared_before_make() {
  :
}

_instance::shared_after_make() {
  :
}

#######################################
# Ensures the shared instance (flow 2): its container runs the image of
# _instance::shared_wanted, created, started or replaced as R3 and R4 say, in
# the default network with the store its only mount, and holds the machine's
# shared hold, shared, for the caller. When master's image does not build and
# a shared container exists, it keeps that one on its image, saying so once;
# with none, it fails (R1).
# Globals:
#   SHARED_CONTAINER, STORE_VOLUME
# Returns:
#   1 when the shared instance can't be made to run.
#######################################
_instance::ensure_shared() {
  local state tag
  _instance::holding shared && return 0
  _instance::shared_wanted || return 1
  if _instance::ensure_container _instance::shared shared "${SHARED_CONTAINER}" \
    "${SHARED_CONTAINER}" "${_INSTANCE_SHARED_TAG}" "${_INSTANCE_SHARED_REPLACE}" \
    -v "${STORE_VOLUME}:/store"; then
    return 0
  fi
  state="$(_instance::container_state "${SHARED_CONTAINER}")"
  [[ -n "${state}" && "${_INSTANCE_SHARED_FLAGS[0]}" == --master ]] || return 1
  _instance::image_exists "${_INSTANCE_SHARED_TAG}" && return 1
  tag="${state#* }"
  printf "shared instance: master's image does not build; keeping %s\n" \
    "${tag}" >&2
  _instance::ensure_container _instance::shared shared "${SHARED_CONTAINER}" \
    "${SHARED_CONTAINER}" "${tag}" no -v "${STORE_VOLUME}:/store"
}
