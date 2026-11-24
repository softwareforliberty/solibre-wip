#!/bin/sh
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

  # The scratch folder holds the failure flag, and goes on every exit.
  scratch=$(mktemp -d)
  trap 'rm -rf -- "${scratch}"' EXIT
  trap 'exit 1' HUP INT TERM
  failed="${scratch}/failed"
  printf '%s\n' "${containers}" | orphans "${suffixes}" \
    | remove_all container --force
  printf '%s\n' "${volumes}" | orphans "${suffixes}" | remove_all volume
  printf '%s\n' "${images}" | orphans "${suffixes}" | remove_all image
  [ ! -e "${failed}" ] || exit 1
}

main "$@"
