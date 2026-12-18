# shellcheck shell=bash
# shellcheck disable=SC2034 # The globals are read by instance.bash.
#
# Seeds (two-instances design, flows 1 and 8): the seed tree a new work volume
# is labelled with, which is built in the shared instance from master's head
# when the store has none, and the one an existing volume's label names, built
# again when it is gone. The commit is read once and is the flow's only input.
#
# Guides: languages/BASH

# What the settling of a new volume's seed chose: a commit or none, and
# whether this shell built the tree.
INSTANCE_NEW_SEED=''
_INSTANCE_SEED_BUILT=''
# Whether R9's line has been printed in this shell.
_INSTANCE_NO_SEED_SAID=''
# The vendor folders of a commit's pins, as `<package dir>=<folder>`.
declare -a _INSTANCE_COMMIT_VENDOR=()

#######################################
# Runs a Store command in the shared instance (tools.store, streamed with the
# tree's tools/ folder). --writer lets it write the seed trees and root file
# systems, --vendor-writer the vendor folders.
# Arguments:
#   [--writer] [--vendor-writer] [--stdin], then the Store's command and its
#   arguments.
#######################################
_instance::store() {
  local -a options=()
  local _INSTANCE_STORE_WRITER='' _INSTANCE_VENDOR_WRITER=''
  while [[ "${1:-}" == --writer || "${1:-}" == --vendor-writer ||
    "${1:-}" == --stdin ]]; do
    case "$1" in
      --writer) _INSTANCE_STORE_WRITER=1 ;;
      --vendor-writer) _INSTANCE_VENDOR_WRITER=1 ;;
      *) options+=(--stdin) ;;
    esac
    shift
  done
  instance::shared ${options[@]+"${options[@]}"} tools -- \
    "${_INSTANCE_PYTHON}" -m tools.store --store "${STORE}" "$@"
}

#######################################
# Chooses none for a new volume, and says why once a run (R9).
# Arguments:
#   The reason.
#######################################
_instance::no_seed() {
  INSTANCE_NEW_SEED=none
  [[ -z "${_INSTANCE_NO_SEED_SAID}" ]] || return 0
  printf 'no seed tree of master: %s; starting empty\n' "$1" >&2
  _INSTANCE_NO_SEED_SAID=1
}

# Succeeds when the store has the seed tree of a commit, fails with 1 when it
# has not and with 2 when its trees can't be listed.
# Arguments:
#   The commit.
_instance::seed_listed() {
  local listed
  listed="$(_instance::store seed list)" || return 2
  grep -qxF -- "$1" <<<"${listed}"
}

# Succeeds when a commit's Makefile has a line that starts with `_seed:`, the
# recipe of the seed tree (R9). Arguments: the commit.
_instance::commit_has_seed_target() {
  git -C "${INSTANCE_ROOT}" show "$1:Makefile" 2>/dev/null \
    | grep -E '^[[:space:]]*_seed:' >/dev/null
}

# Succeeds under R1's exception: master has a head whose image has no sandbox
# labels, so the shared container runs another image than master's.
_instance::seed_exception() {
  [[ -n "$(_instance::master_commit)" ]] && ! _instance::master_has_labels
}

#######################################
# Sets _INSTANCE_COMMIT_VENDOR to the vendor folders of a commit's pins, as
# `<package dir>=<folder>`, from its get.sh files, which it takes into a host
# folder that goes with the run's.
# Arguments:
#   The commit.
# Returns:
#   1 when the files can't be taken.
#######################################
_instance::commit_vendor() {
  local commit="$1" dir
  local -a gets=()
  _INSTANCE_COMMIT_VENDOR=()
  mapfile -t gets < <(git -C "${INSTANCE_ROOT}" ls-tree -r --name-only \
    "${commit}" -- vendor | grep -E '^vendor/[^/]+/[^/]+/get\.sh$' || true)
  ((${#gets[@]} > 0)) || return 0
  dir="$(mktemp -d "${CLEANUP_DIR:?}/vendor.XXXXXX")" || return 1
  git -C "${INSTANCE_ROOT}" archive --format=tar "${commit}" -- "${gets[@]}" \
    | tar -x -C "${dir}" || return 1
  mapfile -t _INSTANCE_COMMIT_VENDOR < <(_instance::vendor_pairs "${dir}")
}

# Runs the seed step: `make _seed` in the shared container's own /os, with no
# network, the commit's vendor folders and the store as a make step sees them,
# under this shell's id, which close ends.
_instance::seed_step() {
  local pair status=0
  local -a words=() vendor=()
  mapfile -t words < <(_instance::kind_options seed)
  for pair in ${_INSTANCE_COMMIT_VENDOR[@]+"${_INSTANCE_COMMIT_VENDOR[@]}"}; do
    vendor+=(--vendor "${pair}")
  done
  _INSTANCE_SHARED_USED=1
  _instance::log_name step seed make _seed
  _instance::item_begin "${_INSTANCE_LOG_NAME}"
  _instance::timer_open '' make _seed
  docker exec "${SHARED_CONTAINER}" "${_INSTANCE_SANDBOX}" run \
    --run "${INSTANCE_HOLD_ID}" \
    --kind seed --tree shared "${words[@]}" \
    ${vendor[@]+"${vendor[@]}"} -- make _seed || status=$?
  _instance::timer_close "${status}"
  _instance::item_end "${status}"
  return "${status}"
}

#######################################
# Prepares, builds and publishes the seed tree of a commit, under the
# `seed-build` hold the caller holds. The archive is written whole on the host
# first, and sent only when `git archive` succeeded, so a cut stream never
# reaches the Store.
# Arguments:
#   The commit.
# Returns:
#   1 when any part fails, the seed abandoned.
#######################################
_instance::seed_run() {
  local commit="$1" archive
  archive="${CLEANUP_DIR:?}/seed-${commit}.tar"
  git -C "${INSTANCE_ROOT}" archive --format=tar "${commit}" >"${archive}" \
    || return 1
  if _instance::store --writer --stdin seed prepare "${commit}" <"${archive}" \
    && _instance::seed_step \
    && _instance::store --writer seed publish "${commit}"; then
    rm -f -- "${archive}"
    return 0
  fi
  rm -f -- "${archive}"
  _instance::store --writer seed abandon || true
  return 1
}

#######################################
# Builds the seed tree of a commit (flow 8): the commit's vendor folders are
# filled, then, under the machine's `seed-build` hold, taken exclusively and
# with the store re-checked once taken, the tree is prepared, built and
# published. After a publish it takes `seeds` shared, then drops `seed-build`,
# so the new tree is never unheld before a volume names it: it returns holding
# `seeds`.
# Arguments:
#   The commit.
# Returns:
#   0 holding seeds; 1 when the build fails, holding neither.
#######################################
_instance::build_seed() {
  local commit="$1" status=0
  _instance::commit_vendor "${commit}" || return 1
  if ((${#_INSTANCE_COMMIT_VENDOR[@]} > 0)); then
    _instance::vendor_fill --commit "${commit}" \
      "${_INSTANCE_COMMIT_VENDOR[@]}" || return 1
  fi
  _instance::hold seed-build exclusive "seed tree ${commit}" || return 1
  # Another run may have built it while this one waited.
  if ! _instance::seed_listed "${commit}"; then
    _instance::seed_run "${commit}" || status=1
  fi
  ((status != 0)) || _instance::hold seeds shared 'the seed trees' || status=1
  _instance::unhold seed-build exclusive
  return "${status}"
}

#######################################
# Settles the seed of a new volume (flow 1): master's head, read once, or none.
# Returns holding `seeds` shared when it chose a commit, which the caller drops
# once the volume is created.
# Globals:
#   INSTANCE_NEW_SEED, _INSTANCE_SEED_BUILT (set)
# Returns:
#   1 when a hold can't be taken.
#######################################
_instance::settle_seed() {
  local commit listed=0
  INSTANCE_NEW_SEED=none
  _INSTANCE_SEED_BUILT=''
  commit="$(_instance::master_commit)"
  if [[ -z "${commit}" ]]; then
    _instance::no_seed 'there is no master'
    return 0
  fi
  if ! _instance::master_has_labels; then
    _instance::no_seed "master's image predates instances"
    return 0
  fi
  if ! _instance::commit_has_seed_target "${commit}"; then
    _instance::no_seed "master's Makefile has no _seed target"
    return 0
  fi
  _instance::seed_listed "${commit}" || listed=$?
  if ((listed == 2)); then
    _instance::no_seed 'the seed trees could not be listed'
    return 0
  fi
  if ((listed == 0)); then
    # Held from here to the volume's creation; a tree gone by now is built.
    _instance::hold seeds shared 'the seed trees' || return 1
    _instance::seed_listed "${commit}" || listed=$?
    ((listed == 0)) || _instance::unhold seeds shared
    if ((listed == 2)); then
      _instance::no_seed 'the seed trees could not be listed'
      return 0
    fi
  fi
  if ((listed != 0)); then
    if ! _instance::build_seed "${commit}"; then
      _instance::no_seed 'its build failed'
      return 0
    fi
    _INSTANCE_SEED_BUILT=1
  fi
  INSTANCE_NEW_SEED="${commit}"
}

#######################################
# Makes a missing work volume, labelled with its checkout's folder and the seed
# settled for it, and drops the `seeds` hold the settling returned with. When
# this run built the seed, prune seeds runs then.
#######################################
_instance::seed_new_volume() {
  local status=0
  _instance::settle_seed || return 1
  _instance::create_volume "${INSTANCE_CONTAINER}" \
    --label "${_INSTANCE_ROOT_LABEL}=${INSTANCE_ROOT}" \
    --label "${_INSTANCE_SEED_LABEL}=${INSTANCE_NEW_SEED}" || status=1
  if _instance::holding seeds; then
    _instance::unhold seeds shared
  fi
  ((status == 0)) || return 1
  [[ -z "${_INSTANCE_SEED_BUILT}" ]] || _instance::prune_seeds
}

#######################################
# Checks that the seed tree an existing volume's label names is in the store,
# before its container's first setup, and builds it again when it is gone. Under
# R1's exception the shared container runs another image than the commit's
# (record 0007), so it builds nothing and the run fails, as a failed rebuild
# does.
# Returns:
#   1 with the named line when the tree is gone and can't be built.
#######################################
_instance::seed_existing_volume() {
  local label listed=0
  label="$(_instance::volume_label "${INSTANCE_CONTAINER}" "${_INSTANCE_SEED_LABEL}")"
  [[ -n "${label}" && "${label}" != none ]] || return 0
  _instance::seed_listed "${label}" || listed=$?
  ((listed == 1)) || return 0
  if ! _instance::seed_exception && _instance::build_seed "${label}"; then
    # The volume's label keeps the tree from prune seeds already.
    _instance::unhold seeds shared
    return 0
  fi
  printf 'instance: seed tree %s could not be rebuilt; %s\n' "${label}" \
    'make clean recreates the instance' >&2
  return 1
}

#######################################
# Removes each seed tree no work volume's label names (State's prune seeds),
# the one place that decides which are in use: takes `seeds` exclusively,
# reads every work volume's label and has the Store prune the rest.
# Arguments:
#   --print to print `seed <commit>` for each tree removed, --dry-run to print
#   each that would be and remove none, or nothing to remove them quietly.
# Returns:
#   1 when the hold can't be taken or the Store fails.
#######################################
_instance::prune_seeds() {
  local mode="${1:-}" name label commit removed status=0
  local -a keep=() kept=()
  _instance::use_shared || return 1
  _instance::hold seeds exclusive 'the seed trees' || return 1
  while read -r name label; do
    [[ -z "${label}" || "${label}" == none ]] && continue
    keep+=(--keep "${label}")
    kept+=("${label}")
  done < <(_instance::volume_seeds)
  if [[ "${mode}" == --dry-run ]]; then
    while read -r commit; do
      [[ " ${kept[*]-} " == *" ${commit} "* ]] || printf 'seed %s\n' "${commit}"
    done < <(_instance::store seed list)
  elif removed="$(_instance::store --writer seed prune ${keep[@]+"${keep[@]}"})"; then
    [[ "${mode}" != --print || -z "${removed}" ]] || printf '%s\n' "${removed}"
  else
    printf 'cleanup: could not remove the unused seed trees\n' >&2
    # A run's own quiet prune never fails the run; a prune asked for does.
    [[ -z "${mode}" ]] || status=1
  fi
  _instance::unhold seeds exclusive
  return "${status}"
}
