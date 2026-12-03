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
# Usage: DRY_RUN=<any> prune-checkouts.sh
#
# Guides: languages/SH
# Test: tests/scripts/prune_checkouts.bats

set -eu

HERE=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
readonly HERE
readonly SUFFIXED='^myfoss-os-.*-[0-9a-f]{6}$'
# Where every container mounts the store.
readonly STORE='/store'

# shellcheck source=scripts/run-times.sh
. "${HERE}/run-times.sh"
# shellcheck source=scripts/cleanup.sh
. "${HERE}/cleanup.sh"

die() {
  printf 'prune-checkouts: %s\n' "$1" >&2
  exit 1
}

# Prints the suffix of each worktree that is listed and whose folder is still
# there. The main checkout and a gone folder have none. Fails when the helper
# fails for a folder that is there, so that no live suffix is ever missed.
live_suffixes() {
  _live_paths=$(git worktree list --porcelain) || return 1
  _live_folders=$(printf '%s\n' "${_live_paths}" | sed -n 's/^worktree //p')
  while IFS= read -r _live_path; do
    [ -d "${_live_path}" ] || continue
    sh "${HERE}/checkout-suffix.sh" "${_live_path}" || return 1
  done <<EOF
${_live_folders}
EOF
}

# Prints the suffixed names among the given names, read from stdin, that end
# with none of the live suffixes, sorted, once each.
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

# Prints, one a line, the name of each volume the Makefile and the gate give
# in a main checkout: the build objects', the store's, ccache's, and each
# vendor package's, which is myfoss-os- and its folder with "-" for "/". A
# checkout's suffix follows them in a worktree. The old clang-tidy cache
# volume is no longer one, so it is reported as unknown until the migration
# removes it (shared-store R48).
known_volumes() {
  printf '%s\n' myfoss-os-build-obj myfoss-os-store myfoss-os-ccache
  for _known_get in "${HERE}"/../vendor/*/*/get.sh; do
    [ -f "${_known_get}" ] || continue
    _known_pkg=${_known_get%/get.sh}
    _known_pkg=${_known_pkg#"${HERE}/../"}
    printf 'myfoss-os-%s\n' "$(printf '%s' "${_known_pkg}" | tr / -)"
  done
}

# Drops, from the clang-tidy cache every checkout shares, the store's
# tidy-cache/ folder, the list of every owner that is neither main nor a live
# worktree, and the keys only those held (shared-tidy-cache R5, shared-store
# R48), through this checkout's image, printing "tidy-cache owner <owner>" for
# each; with DRY_RUN, it only prints. Nothing to do without the store's
# volume, which is not said; without the image, it says so. A container that
# runs `store init` goes first, so the folder is there to mount.
prune_tidy_cache() {
  _tidy_live=$1
  printf '%s\n' "${volumes}" | grep -qx 'myfoss-os-store' || return 0
  _tidy_root=$(CDPATH='' cd -- "${HERE}/.." && pwd)
  _tidy_own=$(sh "${HERE}/checkout-suffix.sh" "${_tidy_root}") || return 1
  _tidy_image="myfoss-os-dev${_tidy_own}"
  if ! printf '%s\n' "${images}" | grep -qxF -- "${_tidy_image}"; then
    printf 'prune-checkouts: no image %s, so the shared clang-tidy cache is left as it is\n' \
      "${_tidy_image}" >&2
    return 0
  fi
  _tidy_owners=main
  for _tidy_suffix in ${_tidy_live}; do
    _tidy_owners="${_tidy_owners} ${_tidy_suffix#-}"
  done
  docker run --rm --network none \
    --name "myfoss-os-prune-checkouts-p$$${_tidy_own}" \
    -v myfoss-os-store:/store -v "${_tidy_root}:/os:ro" -w /os \
    "${_tidy_image}" /opt/solibre-python/bin/python -m tools.store \
    --store "${STORE}" init >/dev/null
  _tidy_mount=$(sh "${HERE}/vendor-folders.sh" --tidy-cache)
  # The mount's words and the owner names hold no space.
  # shellcheck disable=SC2086
  docker run --rm --network none \
    --name "myfoss-os-prune-checkouts-p$$${_tidy_own}" \
    ${_tidy_mount} -v "${_tidy_root}:/os:ro" -w /os \
    "${_tidy_image}" env DRY_RUN="${DRY_RUN:-}" \
    sh scripts/tidy-cache-owners.sh keep ${_tidy_owners}
}

# Prints "prune-checkouts: unknown volume <name>" on stderr for each name read
# from stdin that starts "myfoss-os-" but is no known volume, with or
# without a suffix, such as a misnamed one, sorted. Nothing is removed: a
# naming bug then shows when anyone prunes, rather than as disk use.
report_unknown() {
  # Through the environment: some awks refuse a newline in -v's value.
  KNOWN_VOLUMES=$(known_volumes) awk '
    BEGIN { n = split(ENVIRON["KNOWN_VOLUMES"], base, "\n") }
    /^myfoss-os-/ {
      for (i = 1; i <= n; i++) {
        if ($0 == base[i]) next
        if (index($0, base[i] "-") == 1 && $0 ~ /-[0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f]$/) next
      }
      print "prune-checkouts: unknown volume " $0
    }' | LC_ALL=C sort -u >&2
}

# Prints "<kind> <name>" for each name read from stdin, and removes it with
# "docker <kind> rm", given the options after the kind, unless DRY_RUN is set.
# A failure is remembered in "${failed}", a file, because the loop runs in a
# subshell.
remove_all() {
  _remove_kind=$1
  shift
  while IFS= read -r _remove_name; do
    printf '%s %s\n' "${_remove_kind}" "${_remove_name}"
    [ -z "${DRY_RUN:-}" ] || continue
    docker "${_remove_kind}" rm "$@" "${_remove_name}" >/dev/null \
      || touch "${failed}"
  done
}

main() {
  suffixes=$(live_suffixes) || die 'cannot list the worktrees'
  containers=$(docker container ls --all --format '{{.Names}}') \
    || die 'cannot list the Docker names'
  volumes=$(docker volume ls --format '{{.Name}}') \
    || die 'cannot list the Docker names'
  images=$(docker image ls --format '{{.Repository}}') \
    || die 'cannot list the Docker names'

  # The scratch folder, made below, holds the failure flag.
  failed="${CLEANUP_DIR}/failed"
  printf '%s\n' "${containers}" | orphans "${suffixes}" \
    | remove_all container --force
  printf '%s\n' "${volumes}" | orphans "${suffixes}" | remove_all volume
  printf '%s\n' "${images}" | orphans "${suffixes}" | remove_all image
  prune_tidy_cache "${suffixes}" || touch "${failed}"
  printf '%s\n' "${volumes}" | report_unknown
  [ ! -e "${failed}" ] || exit 1
}

# The cleanup is this shell's, not the subshell of run_timed's, so an end of
# the script by a signal removes the scratch folder and the container the
# subshell started, by this shell's pid and the checkout's suffix. A helper
# that fails leaves the suffix empty; main reports the failure itself.
cleanup_init "$(sh "${HERE}/checkout-suffix.sh" "${HERE}/.." 2>/dev/null || true)"
run_timed prune-checkouts main "$@"
