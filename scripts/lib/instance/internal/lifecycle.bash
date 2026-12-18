# shellcheck shell=bash
# shellcheck disable=SC2034 # The globals are read by instance.bash.
#
# The lifecycle of the instances' containers and volumes (R1 to R6): the one
# place that creates, starts, replaces, removes and lists them, and that reads
# what labels they carry.
#
# Guides: languages/BASH

# Where the setup is in every container.
readonly _INSTANCE_SANDBOX=/usr/local/libexec/solibre/step-sandbox

# Whether the shared instance was opened for the ensure in hand, which then
# drops its hold again.
_INSTANCE_SHARED_FOR_ENSURE=''

# The label of a container and a work volume that names the folder of the
# checkout they belong to, and the work volume's that names its seed.
readonly _INSTANCE_ROOT_LABEL=org.solibre.root
readonly _INSTANCE_SEED_LABEL=org.solibre.seed
# The CPU share of a checkout's container that build/instance-cpus limits, an
# eighth of the default 1024, so the other containers come first.
readonly _INSTANCE_LIMITED_SHARES=128
# The label of an image whose value 1 says its step sandbox takes
# --log-*, log and log-read (the step-log design, Sandbox label).
readonly _INSTANCE_SANDBOX_LABEL=org.solibre.step-log

#######################################
# Runs the image builder of the context's tree, which names the image of that
# tree's Dockerfile and docker/ and builds it. INSTANCE_BUILD_IMAGE names
# another builder, for the tests.
# Globals:
#   INSTANCE_BUILD_IMAGE, INSTANCE_TREE_DIR
# Arguments:
#   The builder's options.
#######################################
_instance::build_image() {
  local status=0 arg
  local builder="${INSTANCE_BUILD_IMAGE:-${INSTANCE_TREE_DIR:?}/scripts/image-build/build-dev-image.sh}"
  # Naming the tag is no build, and may be read in a command substitution.
  for arg in "$@"; do
    if [[ "${arg}" == --print-tag ]]; then
      sh "${builder}" "$@"
      return
    fi
  done
  _instance::log_name build '' "${@:--}"
  _instance::item_begin "${_INSTANCE_LOG_NAME}"
  sh "${builder}" "$@" || status=$?
  _instance::item_end "${status}"
  return "${status}"
}

# Prints "<running> <image>" of a container, or nothing when there is none.
# Arguments:
#   The container's name.
_instance::container_state() {
  docker container inspect --format '{{.State.Running}} {{.Config.Image}}' \
    "$1" 2>/dev/null || true
}

# Prints "<running> <image> <id>" of a container, or nothing when there is
# none: the state and the id in one call. Arguments: the container's name.
_instance::container_state_and_id() {
  docker container inspect \
    --format '{{.State.Running}} {{.Config.Image}} {{.Id}}' "$1" \
    2>/dev/null || true
}

# Prints the id of a container, or nothing when there is none.
# Arguments:
#   The container's name.
_instance::container_id() {
  docker container inspect --format '{{.Id}}' "$1" 2>/dev/null || true
}

# Prints a label of a container, or nothing. Arguments: the name, the label.
_instance::container_label() {
  docker container inspect --format "{{index .Config.Labels \"$2\"}}" "$1" \
    2>/dev/null || true
}

# Succeeds when a volume exists. Arguments: the name.
_instance::volume_exists() {
  docker volume inspect "$1" >/dev/null 2>&1
}

# Prints a label of a volume, or nothing. Arguments: the name, the label.
_instance::volume_label() {
  docker volume inspect --format "{{index .Labels \"$2\"}}" "$1" \
    2>/dev/null || true
}

# Succeeds when an image of the tag exists. Arguments: the tag.
_instance::image_exists() {
  docker image inspect "$1" >/dev/null 2>&1
}

#######################################
# Prints the options that give a container its capabilities and seccomp
# profile, one a line, from its image's labels alone (R17, record 0007): the
# host reads no file of docker/instance/. The profile is written to the file
# given, which lies in the run's cleanup folder.
# Arguments:
#   The image's tag, the file for the profile.
# Returns:
#   1 when the image has no such labels.
#######################################
_instance::label_options() {
  local caps cap
  local -a cap_list
  caps="$(docker image inspect --format \
    '{{index .Config.Labels "org.solibre.capabilities"}}' "$1")" || return 1
  [[ -n "${caps}" ]] || return 1
  docker image inspect --format \
    '{{index .Config.Labels "org.solibre.seccomp"}}' "$1" >"$2" || return 1
  [[ -s "$2" ]] || return 1
  IFS=, read -ra cap_list <<<"${caps}"
  for cap in "${cap_list[@]}"; do
    printf '%s\n%s\n' --cap-add "${cap}"
  done
  printf '%s\n%s\n' --security-opt "seccomp=$2"
  printf '%s\n%s\n' --security-opt no-new-privileges
}

# Creates a volume, the one place that does. Another creator's volume of the
# name is not a failure: it is theirs and ours.
# Arguments:
#   The volume's name, then the options of docker volume create, its labels.
_instance::create_volume() {
  local name="$1"
  shift
  _instance::volume_exists "${name}" \
    || docker volume create "$@" "${name}" >/dev/null 2>&1 \
    || _instance::volume_exists "${name}"
}

#######################################
# Creates the container when it is missing, from the image of the tag with the
# image's labelled capabilities and profile, and starts it when it does not
# run. A name conflict, which another creator's container makes, is not a
# failure: the container is then theirs and ours.
# Globals:
#   CLEANUP_DIR
# Arguments:
#   The tag, the name, its state ("<running> <image>" or nothing), then the
#   options of docker create that are the kind's own.
#######################################
_instance::create_start() {
  local tag="$1" name="$2" state="$3" profile labelled
  local -a options
  shift 3
  if [[ -z "${state}" ]]; then
    profile="$(mktemp "${CLEANUP_DIR:?}/seccomp.XXXXXX")" || return 1
    if ! labelled="$(_instance::label_options "${tag}" "${profile}")"; then
      instance::err "image ${tag} has no sandbox labels"
      return 1
    fi
    mapfile -t options <<<"${labelled}"
    docker create --init --name "${name}" "${options[@]}" \
      -e PYTHONDONTWRITEBYTECODE=1 "$@" "${tag}" sleep infinity \
      >/dev/null 2>&1 || [[ -n "$(_instance::container_state "${name}")" ]] \
      || return 1
    rm -f -- "${profile}"
    state="$(_instance::container_state "${name}")"
  fi
  [[ "${state%% *}" == true ]] || docker start "${name}" >/dev/null || return 1
}

#######################################
# Builds the image of a tag when it is missing, then creates, starts or
# replaces the container, all under the machine's image hold, so no run
# removes an image another is about to make a container from. The profile's
# functions say what is the kind's own: its prepare (the volume), its build
# of the image and its first setup.
# Arguments:
#   The profile, the container's name, the tag, then the options of docker
#   create.
#######################################
_instance::make_container() {
  local profile="$1" name="$2" tag="$3" state status=0 built=''
  shift 3
  _instance::hold image exclusive 'the dev images' || return 1
  # The image first: a container that runs another one is removed only once
  # this one is there, so one whose replacement does not build is kept.
  "${profile}_prepare" \
    && {
      _instance::image_exists "${tag}" \
        || { "${profile}_build" >/dev/null && built=1; }
    } \
    && {
      state="$(_instance::container_state "${name}")"
      if [[ -n "${state}" && "${state#* }" != "${tag}" ]]; then
        docker container rm -f "${name}" >/dev/null 2>&1 || true
        state=''
      fi
      _instance::create_start "${tag}" "${name}" "${state}" "$@"
    } \
    && "${profile}_init" || status=$?
  # The image hold spans the build, the container's making and the collection,
  # so no run removes an image another is about to make a container from.
  ((status != 0)) || [[ -z "${built}" ]] || _instance::collect_images
  _instance::unhold image exclusive
  return "${status}"
}

#######################################
# Replaces a container that runs another image than the tag's: takes its hold
# exclusively, which waits for every other user (R16), makes it run the image,
# then takes it shared and drops the exclusive hold (flow 1).
# Arguments:
#   The profile, the hold's name, what R16 calls it, the container's name, the
#   tag, then the options of docker create.
#######################################
_instance::replace_container() {
  local profile="$1" hold="$2" what="$3" name="$4" tag="$5"
  shift 5
  local status=0
  _instance::hold "${hold}" exclusive "${what}" || return 1
  # The machine's holds go before the container's shared one is taken: the
  # order of holds is the container's first (State).
  "${profile}_before_make" \
    && _instance::make_container "${profile}" "${name}" "${tag}" "$@" \
    || status=1
  "${profile}_after_make"
  ((status != 0)) || _instance::hold "${hold}" shared "${what}" || status=1
  _instance::unhold "${hold}" exclusive
  return "${status}"
}

#######################################
# Makes a container run the image of a tag: creates it when missing, starts it
# when stopped, and replaces it, keeping its volume, only when it runs another
# image (R3, R4). A run whose container runs the image takes the container's
# hold shared at once and checks its id after, going back to look when it
# changed; one whose image differs replaces it, holding no shared hold of it
# itself. A shell that holds the container already uses it as it runs, and
# never replaces it. It ends holding the container shared.
# Arguments:
#   The profile, the hold's name, what R16 calls it, the container's name, the
#   tag, whether it may be replaced (yes or no), then the options of docker
#   create.
#######################################
_instance::ensure_container() {
  local profile="$1" hold="$2" what="$3" name="$4" tag="$5" replace="$6"
  local state id
  shift 6
  [[ "${replace}" == yes ]] && ! _instance::holding "${hold}" || replace=no
  while :; do
    state="$(_instance::container_state_and_id "${name}")"
    id="${state##* }"
    state="${state% *}"
    if [[ "${replace}" == yes && -n "${state}" && "${state#* }" != "${tag}" ]]; then
      _instance::log_note "replacing container ${name}: it runs image" \
        "${state#* }, and the tree's inputs make ${tag}"
      _instance::replace_container "${profile}" "${hold}" "${what}" "${name}" \
        "${tag}" "$@"
      return
    fi
    _instance::hold "${hold}" shared "${what}" || return 1
    if [[ "${id}" != "$(_instance::container_id "${name}")" ]]; then
      _instance::unhold "${hold}" shared
      continue
    fi
    # Missing, or stopped: made to run, a stopped one as the image it has.
    if [[ "${state%% *}" != true ]]; then
      [[ -z "${state}" ]] || tag="${state#* }"
      if [[ -n "${state}" ]]; then
        _instance::log_note "starting the stopped container ${name} (image ${tag})"
      else
        _instance::log_note "creating container ${name} from image ${tag}," \
          "with options: $*"
      fi
      "${profile}_before_make" || return 1
      _instance::make_container "${profile}" "${name}" "${tag}" "$@" \
        || return 1
      "${profile}_after_make"
    fi
    return 0
  done
}

#######################################
# Prints the checkout's own options of docker create: no network, the label
# naming its folder, and its folder, work volume and the store as mounts.
# When the checkout's build/instance-cpus names CPUs, as 0-2 or 0,2, the
# container runs on those alone, at a low share, so its builds leave the
# machine's other CPUs to the desktop and QEMU; make's -j$(nproc) follows the
# set, as it would not follow --cpus. A container keeps the setting until it
# is replaced.
# Globals:
#   INSTANCE_CONTAINER, INSTANCE_ROOT
#######################################
_instance::checkout_create_options() {
  printf '%s\n' --network none --label "${_INSTANCE_ROOT_LABEL}=${INSTANCE_ROOT}" \
    -v "${INSTANCE_ROOT}:/checkout" -v "${INSTANCE_CONTAINER}:/work" \
    -v "${STORE_VOLUME}:/store"
  _instance::cpu_options "${INSTANCE_ROOT}/build/instance-cpus"
}

#######################################
# Prints the docker create options of a CPU set file, or nothing when there is
# none. A file that names no CPU set is refused, so a mistyped one is seen.
# Arguments:
#   The file.
# Returns:
#   1 when the file holds anything but a CPU set.
#######################################
_instance::cpu_options() {
  local cpus
  [[ -f "$1" ]] || return 0
  cpus="$(tr -d '[:space:]' <"$1")"
  if [[ ! "${cpus}" =~ ^[0-9]+(-[0-9]+)?(,[0-9]+(-[0-9]+)?)*$ ]]; then
    instance::err "$1 names no CPU set, as 0-2: ${cpus}"
    return 1
  fi
  printf '%s\n' --cpuset-cpus "${cpus}" --cpu-shares "${_INSTANCE_LIMITED_SHARES}"
}

# The checkout profile's functions, which _instance::make_container calls.

# The work volume was made by before_make, with the seed settled for it (R9),
# before the image hold, which a seed build never spans.
_instance::checkout_prepare() {
  :
}

# Builds the image of the tree's inputs, which the checkout runs.
_instance::checkout_build() {
  _instance::build_image --quiet
}

# Opens the shared instance before the checkout's container is made, as flow 1
# says, when the container is to be created, started or replaced: a checkout
# instance made first makes the shared one (R3). Then settles the seed: a
# missing volume is made with it, an existing one's is checked. The ensure
# drops the shared hold again.
_instance::checkout_before_make() {
  _instance::holding shared || _INSTANCE_SHARED_FOR_ENSURE=1
  _instance::ensure_shared || return 1
  if _instance::volume_exists "${INSTANCE_CONTAINER}"; then
    _instance::seed_existing_volume
  else
    _instance::seed_new_volume
  fi
}

# Drops the shared instance's hold again, if before_make took it.
_instance::checkout_after_make() {
  [[ -z "${_INSTANCE_SHARED_FOR_ENSURE}" ]] && return 0
  _instance::unhold shared shared
  _INSTANCE_SHARED_FOR_ENSURE=''
}

# Runs the container's first setup with the volume's label for its seed.
_instance::checkout_init() {
  docker exec "${INSTANCE_CONTAINER}" "${_INSTANCE_SANDBOX}" init --seed \
    "$(_instance::volume_label "${INSTANCE_CONTAINER}" "${_INSTANCE_SEED_LABEL}")"
}

#######################################
# Refuses an instance whose container or work volume names another folder than
# the checkout's (R2): a checkout whose path hashes the same, say. Nothing is
# used, created or removed, and no hold is taken.
# Globals:
#   INSTANCE_CONTAINER, INSTANCE_ROOT
# Returns:
#   1 with R2's line, when one does.
#######################################
_instance::check_belongs() {
  local label
  for label in "$(_instance::container_label "${INSTANCE_CONTAINER}" \
    "${_INSTANCE_ROOT_LABEL}")" "$(_instance::volume_label \
      "${INSTANCE_CONTAINER}" "${_INSTANCE_ROOT_LABEL}")"; do
    if [[ -n "${label}" && "${label}" != "${INSTANCE_ROOT}" ]]; then
      printf 'instance: %s belongs to %s; make prune-checkouts removes it %s\n' \
        "${INSTANCE_CONTAINER}" "${label}" 'once that folder is gone' >&2
      return 1
    fi
  done
}

#######################################
# Ensures the checkout's instance (flow 1, without the shared instance and the
# seeds): its container runs the image of the tree's inputs, created, started
# or replaced as R3 and R4 say, and its first setup has run. The checkout's
# container hold stays held, shared, for the caller's run.
# Globals:
#   INSTANCE_CONTAINER
#######################################
_instance::ensure_checkout() {
  local tag status=0 listed
  local -a options
  _instance::check_belongs || return 1
  tag="$(_instance::build_image --print-tag)" || return 1
  listed="$(_instance::checkout_create_options)" || return 1
  mapfile -t options <<<"${listed}"
  _INSTANCE_SHARED_FOR_ENSURE=''
  _instance::ensure_container _instance::checkout container \
    "${INSTANCE_CONTAINER}" "${INSTANCE_CONTAINER}" "${tag}" yes \
    "${options[@]}" || status=$?
  _instance::checkout_after_make
  return "${status}"
}

# Removes a checkout instance's container and volume, refusing the shared
# instance's names and any name Docker names does not form. A thing that is
# still there afterwards is reported as shared-store R6 words it, once, and
# fails the call; one that was never there is no failure.
# Arguments:
#   The checkout name.
# Returns:
#   1 when the name is refused or a removal failed.
_instance::remove_checkout() {
  local name status=0
  name="$(instance_container "$1")"
  [[ "${name}" != "${SHARED_CONTAINER}" && "${name}" != "${STORE_VOLUME}" ]] \
    || return 1
  instance_is_checkout_name "${name}" || {
    printf 'remove-checkout: not a checkout instance name: %s\n' "$1" >&2
    return 1
  }
  docker container rm -f "${name}" >/dev/null 2>&1 \
    || ! docker container inspect "${name}" >/dev/null 2>&1 \
    || status=1
  docker volume rm "${name}" >/dev/null 2>&1 \
    || ! docker volume inspect "${name}" >/dev/null 2>&1 \
    || status=1
  ((status == 0)) || printf 'cleanup: could not remove %s\n' "${name}" >&2
  return "${status}"
}

# Prints each container and volume of the project: its kind, its name and the
# folder its label names (R2), for prune, the only listing of Docker there is.
_instance::project_names() {
  docker container ls --all --filter "name=^${NAME_PREFIX}-" \
    --format "container {{.Names}} {{.Label \"${_INSTANCE_ROOT_LABEL}\"}}"
  docker volume ls --filter "name=^${NAME_PREFIX}-" \
    --format "volume {{.Name}} {{.Label \"${_INSTANCE_ROOT_LABEL}\"}}"
}

# Removes an image, and says on stderr when it is still there afterwards, as
# shared-store R6 words it. An image that was never there is no failure.
# Arguments:
#   The image's tag.
_instance::remove_image() {
  if ! docker image rm "$1" >/dev/null 2>&1 && _instance::image_exists "$1"; then
    printf 'cleanup: could not remove %s\n' "$1" >&2
  fi
}

# Prints each work volume's name and the seed it is labelled with, for prune
# seeds, the only reader of the labels.
_instance::volume_seeds() {
  docker volume ls --filter "name=^${NAME_PREFIX}-" \
    --format "{{.Name}} {{.Label \"${_INSTANCE_SEED_LABEL}\"}}"
}
