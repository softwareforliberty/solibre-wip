#!/bin/sh
# shellcheck disable=SC2329 # run_timed runs main, which ShellCheck can't see.
#
# Remove the Docker containers, images and volumes of linked worktrees that no
# longer exist. A suffixed name is one that starts "myfoss-os-" and ends in "-" and six
# lowercase hex digits (see checkout-suffix.sh), which no main checkout's name
# does. It is orphaned when it ends with the suffix of none of this repository's
# worktrees. Prints "container <name>" for each orphaned container (the gate's,
# gate-speed R8), then "volume <name>" for each orphaned volume and then
# "image <name>" for each orphaned image, sorted by name, and removes them: the
# containers first, running or not, as no image a container uses can go.
# With DRY_RUN set to anything not empty it prints and removes nothing. A name
# that can't be removed is reported by docker, and the exit status is 1 at the
# end, after the others.
#
# It knows only this repository's worktrees, so it takes the suffixed names of
# another clone's worktrees on the same Docker for orphans.
#
# Beside that (shared-store R36 to R39), it removes each run volume and tree
# volume whose process is no longer running, and each vendor folder of the
# store that no live worktree pins and no running container mounts, printing
# "volume <name>" and "vendor <folder>"; a worktree whose pins can't be read
# removes no vendor folder, which it says, and the exit status is 1 at the end.
# It reports, on stderr and removing none, each container, image and volume
# named "myfoss-os-..." that the project does not name, and each throwaway
# worktree of vibes it finds left, and ends with the store's size against its
# cap.
#
# Usage: DRY_RUN=<any> prune-checkouts.sh
#
# Guides: languages/SH
# Test: tests/scripts/prune_checkouts.bats

set -eu

HERE=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
readonly HERE
# The image builder, which names this checkout's image; a seam for the tests.
readonly IMAGE_BUILDER="${IMAGE_BUILDER:-${HERE}/build-image.sh}"
readonly SUFFIXED='^myfoss-os-.*-[0-9a-f]{6}$'
# A checkout's suffix, which a main checkout lacks, as an extended regex.
readonly OPTIONAL_SUFFIX='(-.+-[0-9a-f]{6})?'
# The names the project gives (shared-store Interfaces), as extended regexes.
# The store has no suffix, as every checkout shares it.
readonly KNOWN_VOLUMES="^myfoss-os-(store|build-obj${OPTIONAL_SUFFIX}|(run|tree)-.+-p[0-9]+${OPTIONAL_SUFFIX})\$"
readonly KNOWN_IMAGES="^myfoss-os-dev(-amd64)?${OPTIONAL_SUFFIX}\$"
readonly KNOWN_CONTAINERS="^myfoss-os-(gate${OPTIONAL_SUFFIX}|.+-p[0-9]+${OPTIONAL_SUFFIX})\$"
# Where every container mounts the store.
readonly STORE='/store'
readonly PYTHON='/opt/solibre-python/bin/python'

# shellcheck source=scripts/run-times.sh
. "${HERE}/run-times.sh"
# shellcheck source=scripts/cleanup.sh
. "${HERE}/cleanup.sh"

die() {
  printf 'prune-checkouts: %s\n' "$1" >&2
  exit 1
}

# Prints the folder of each worktree that is listed and still there, one a
# line. Fails when git can't list them.
live_paths() {
  _paths_list=$(git worktree list --porcelain) || return 1
  printf '%s\n' "${_paths_list}" | sed -n 's/^worktree //p' \
    | while IFS= read -r _paths_path; do
      if [ -d "${_paths_path}" ]; then
        printf '%s\n' "${_paths_path}"
      fi
    done
}

# Prints the suffix of each worktree folder given, one a line on stdin. The
# main checkout has none. Fails when the helper fails for a folder, so that no
# live suffix is ever missed.
live_suffixes() {
  while IFS= read -r _live_path; do
    [ -n "${_live_path}" ] || continue
    sh "${HERE}/checkout-suffix.sh" "${_live_path}" || return 1
  done
}

# Prints the names among the given names, read from stdin, that end with none
# of the live suffixes, sorted, once each.
orphans() {
  _orphans_live=$1
  grep -E "${SUFFIXED}" | while IFS= read -r _orphans_name; do
    _orphans_is_live=false
    for _orphans_suffix in ${_orphans_live}; do
      case "${_orphans_name}" in
        *"${_orphans_suffix}") _orphans_is_live=true ;;
        *) ;;
      esac
    done
    if [ "${_orphans_is_live}" = false ]; then
      printf '%s\n' "${_orphans_name}"
    fi
  done | LC_ALL=C sort -u
}

# Prints the run volumes, or with "tree" the tree volumes, among the volume
# names read from stdin, whose process is no longer running: the pid is the
# number after the last "-p" before the checkout's suffix. A name that is also
# an orphan, which ${orphan_volumes} lists, is left to that step.
dead_run_volumes() {
  grep -E "^myfoss-os-$1-.+-p[0-9]+${OPTIONAL_SUFFIX}\$" \
    | while IFS= read -r _dead_name; do
      _dead_pid=$(printf '%s\n' "${_dead_name}" \
        | sed -E 's/^myfoss-os-(run|tree)-.*-p([0-9]+)(-.*-[0-9a-f]{6})?$/\2/')
      if kill -0 "${_dead_pid}" 2>/dev/null; then
        continue
      fi
      if printf '%s\n' "${orphan_volumes}" | grep -qxF -- "${_dead_name}"; then
        continue
      fi
      printf '%s\n' "${_dead_name}"
    done | LC_ALL=C sort -u
}

# Prints the vendor folder of each package dir of each worktree folder read
# from stdin, one a line. A worktree whose pins can't be read is named on
# stderr and fails the call, after the others are read, as no folder may then
# be removed: its pins could be any folder.
live_pins() {
  _pins_unreadable=false
  while IFS= read -r _pins_path; do
    [ -n "${_pins_path}" ] || continue
    for _pins_get in "${_pins_path}"/vendor/*/*/get.sh; do
      [ -f "${_pins_get}" ] || continue
      if ! _pins_line=$(sh "${HERE}/vendor-folders.sh" "${_pins_get%/get.sh}" 2>/dev/null); then
        printf 'prune-checkouts: cannot read the pins of %s, so no vendor folder is removed\n' \
          "${_pins_path}" >&2
        _pins_unreadable=true
        break
      fi
      printf '%s\n' "${_pins_line##* }"
    done
  done
  [ "${_pins_unreadable}" = false ]
}

# Prints the vendor folder each running container mounts, as Docker lists
# them when this runs (shared-store F3 (e)). Fails when Docker can't say.
running_mounts() {
  _running_names=$(docker container ls --format '{{.Names}}') || return 1
  [ -n "${_running_names}" ] || return 0
  # The container names hold no space.
  # shellcheck disable=SC2086
  docker container inspect \
    --format '{{range .HostConfig.Mounts}}{{with .VolumeOptions}}{{.Subpath}}{{end}}{{"\n"}}{{end}}' \
    ${_running_names} | sed -n 's|^vendor/||p'
}

# Runs the store's tool in one container of this checkout's image, which
# mounts the store whole and the checkout read-only; ${store_image} is the
# image and ${store_own} the checkout's suffix. The arguments are the tool's.
store_tool() {
  docker run --rm --network none \
    --name "myfoss-os-prune-checkouts-p$$${store_own}" \
    -v myfoss-os-store:/store -v "${store_root}:/os:ro" -w /os \
    "${store_image}" "${PYTHON}" -m tools.store --store "${STORE}" "$@"
}

# Removes the vendor folders no live worktree pins and no running container
# mounts, through the store's tool, which removes each under the lock a fill
# of it takes (shared-store R36); with DRY_RUN, it only prints them. Without
# the pins of every live worktree, and the running containers' mounts, it
# removes none, which it says on stderr, and fails.
prune_vendor() {
  _vendor_paths=$1
  _vendor_keep=$(printf '%s\n' "${_vendor_paths}" | live_pins) || {
    store_tool init >/dev/null
    return 1
  }
  _vendor_mounted=$(running_mounts) || {
    printf "prune-checkouts: cannot list the running containers' mounts, so no vendor folder is removed\n" >&2
    store_tool init >/dev/null
    return 1
  }
  set -- vendor prune
  [ -z "${DRY_RUN:-}" ] || set -- "$@" --dry-run
  _vendor_names=$(printf '%s\n%s\n' "${_vendor_keep}" "${_vendor_mounted}" | sed '/^$/d' | LC_ALL=C sort -u)
  if [ -n "${_vendor_names}" ]; then
    set -- "$@" --keep
    while IFS= read -r _vendor_name; do
      set -- "$@" "${_vendor_name}"
    done <<EOF
${_vendor_names}
EOF
  fi
  store_tool "$@"
}

# Drops, from the clang-tidy cache every checkout shares, the store's
# tidy-cache/ folder, the list of every owner that is neither main nor a live
# worktree, and the keys only those held (shared-tidy-cache R5, shared-store
# R48), through this checkout's image, printing "tidy-cache owner <owner>" for
# each; with DRY_RUN, it only prints. The store's folders are made by the
# container before it, which runs the store's tool.
prune_tidy_cache() {
  _tidy_live=$1
  _tidy_mount=$(sh "${HERE}/vendor-folders.sh" --tidy-cache)
  _tidy_owners=main
  for _tidy_suffix in ${_tidy_live}; do
    _tidy_owners="${_tidy_owners} ${_tidy_suffix#-}"
  done
  # The mount's words and the owner names hold no space.
  # shellcheck disable=SC2086
  docker run --rm --network none \
    --name "myfoss-os-prune-checkouts-p$$${store_own}" \
    ${_tidy_mount} -v "${store_root}:/os:ro" -w /os \
    "${store_image}" env DRY_RUN="${DRY_RUN:-}" \
    sh scripts/tidy-cache-owners.sh keep ${_tidy_owners}
}

# The store's part of the prune: its vendor folders and clang-tidy's cache,
# which need the store's volume and this checkout's image. Nothing to do
# without the store's volume, which is not said; without the image, it says so.
# Sets ${store_image}, which is empty when the store can't be used, for the
# size line at the end. Fails when the vendor step did.
prune_store() {
  _store_paths=$1
  _store_live=$2
  store_image=
  printf '%s\n' "${volumes}" | grep -qx 'myfoss-os-store' || return 0
  store_root=$(CDPATH='' cd -- "${HERE}/.." && pwd)
  store_own=$(sh "${HERE}/checkout-suffix.sh" "${store_root}") || return 1
  # The image of this checkout's inputs, which the image builder names and
  # builds when it is missing (two-instances R6).
  if ! store_image=$(sh "${IMAGE_BUILDER}" --quiet); then
    store_image=
    printf 'prune-checkouts: no image of this checkout, so no vendor folder is removed\n' >&2
    printf 'prune-checkouts: no image of this checkout, so the shared clang-tidy cache is left as it is\n' >&2
    return 0
  fi
  _store_status=0
  prune_vendor "${_store_paths}" || _store_status=1
  prune_tidy_cache "${_store_live}" || _store_status=1
  return "${_store_status}"
}

# Prints "store <y> GB of <cap> GB", the size of the store's entries against
# the cap, through the store's tool, when the store can be used.
print_store_size() {
  [ -n "${store_image}" ] || return 0
  # The setting's name and "-e" are two words, given only when it is set.
  # shellcheck disable=SC2086
  docker run --rm --network none \
    --name "myfoss-os-prune-checkouts-p$$${store_own}" \
    ${SOLIBRE_STORE_CAP_GB+-e SOLIBRE_STORE_CAP_GB} \
    -v myfoss-os-store:/store -v "${store_root}:/os:ro" -w /os \
    "${store_image}" "${PYTHON}" -m tools.store --store "${STORE}" size
}

# Prints "prune-checkouts: unknown <kind> <name>" on stderr for each name read
# from stdin that starts "myfoss-os-" but matches none of the project's names,
# the extended regex given, with or without a suffix, sorted. Nothing is
# removed: a naming bug then shows when anyone prunes, rather than as disk use.
report_unknown() {
  _unknown_kind=$1
  _unknown_known=$2
  { grep -E '^myfoss-os-' || true; } | { grep -vE "${_unknown_known}" || true; } \
    | LC_ALL=C sort -u | while IFS= read -r _unknown_name; do
    printf 'prune-checkouts: unknown %s %s\n' "${_unknown_kind}" "${_unknown_name}" >&2
  done
}

# Prints "prune-checkouts: throwaway worktree left: <path>" on stderr for each
# folder read from stdin that is a worktree of vibes' gate or rules-bite, sorted.
report_throwaway() {
  while IFS= read -r _throwaway_path; do
    case "${_throwaway_path##*/}" in
      vibes-gate-* | rules-bite-*)
        printf 'prune-checkouts: throwaway worktree left: %s\n' "${_throwaway_path}"
        ;;
      *) ;;
    esac
  done | LC_ALL=C sort >&2
}

# Prints "<kind> <name>" for each name read from stdin, and removes it with
# "docker <kind> rm", given the options after the kind, unless DRY_RUN is set.
# A failure is remembered in "${failed}", a file, because the loop runs in a
# subshell.
remove_all() {
  _remove_kind=$1
  shift
  while IFS= read -r _remove_name; do
    [ -n "${_remove_name}" ] || continue
    printf '%s %s\n' "${_remove_kind}" "${_remove_name}"
    [ -z "${DRY_RUN:-}" ] || continue
    docker "${_remove_kind}" rm "$@" "${_remove_name}" >/dev/null \
      || touch "${failed}"
  done
}

main() {
  paths=$(live_paths) || die 'cannot list the worktrees'
  suffixes=$(printf '%s\n' "${paths}" | live_suffixes) \
    || die 'cannot list the worktrees'
  containers=$(docker container ls --all --format '{{.Names}}') \
    || die 'cannot list the Docker names'
  volumes=$(docker volume ls --format '{{.Name}}') \
    || die 'cannot list the Docker names'
  images=$(docker image ls --format '{{.Repository}}') \
    || die 'cannot list the Docker names'

  # The scratch folder, made below, holds the failure flag.
  failed="${CLEANUP_DIR}/failed"
  orphan_volumes=$(printf '%s\n' "${volumes}" | orphans "${suffixes}")
  printf '%s\n' "${containers}" | orphans "${suffixes}" \
    | remove_all container --force
  printf '%s\n' "${orphan_volumes}" | remove_all volume
  # A tree volume lies over a run volume, so it goes first.
  printf '%s\n' "${volumes}" | dead_run_volumes tree | remove_all volume
  printf '%s\n' "${volumes}" | dead_run_volumes run | remove_all volume
  printf '%s\n' "${images}" | orphans "${suffixes}" | remove_all image
  prune_store "${paths}" "${suffixes}" || touch "${failed}"
  printf '%s\n' "${containers}" | report_unknown container "${KNOWN_CONTAINERS}"
  printf '%s\n' "${images}" | report_unknown image "${KNOWN_IMAGES}"
  printf '%s\n' "${volumes}" | report_unknown volume "${KNOWN_VOLUMES}"
  printf '%s\n' "${paths}" | report_throwaway
  print_store_size || touch "${failed}"
  [ ! -e "${failed}" ] || exit 1
}

# The cleanup is this shell's, not the subshell of run_timed's, so an end of
# the script by a signal removes the scratch folder and the container the
# subshell started, by this shell's pid and the checkout's suffix. A helper
# that fails leaves the suffix empty; main reports the failure itself.
cleanup_init "$(sh "${HERE}/checkout-suffix.sh" "${HERE}/.." 2>/dev/null || true)"
run_timed prune-checkouts main "$@"
