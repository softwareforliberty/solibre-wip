#!/bin/sh
# shellcheck disable=SC2329 # run_timed runs main, which ShellCheck can't see.
#
# Task: removes the Docker instances of checkouts that no longer exist
#
# When:    by hand, or make prune, to remove instances of checkouts that are
#          gone.
# How:     run (sh) on the Mac.
# Started: a person or agent (make prune-checkouts).
#
# Remove the Docker containers and volumes of checkout instances whose
# checkout is gone (two-instances R31), and what only they kept in the store.
#
# A checkout instance (R2) is live when its labelled folder exists, is the top
# of a git worktree, and names the instance's checkout, in any clone of the
# repository; an instance with no label is live when its checkout name is
# that of a worktree of this repository. Prints "container <name>" for each
# other container, then "volume <name>" for each other volume, sorted, and
# removes each name's pair through scripts/instance, which refuses the shared
# instance's names and any name Docker names do not form. Then it removes
# the dev images no container runs (two-instances R6), each seed tree no
# work volume names, printing "seed <commit>", and each vendor folder that
# no live checkout of any clone pins and no running step sees, printing
# "vendor <folder>", under the lock a fill of it takes (shared-store R36);
# a worktree whose pins can't be read, or steps whose folders can't be listed,
# remove no vendor folder, which it says, and the exit status is 1 at the
# end. The clang-tidy cache every checkout shares loses the lists of owners
# that are neither main nor a live worktree nor a live checkout of any
# clone. Each run's scratch folder under TMPDIR (remove-what-a-run-made.sh's
# solibre-run.<pid>.*) whose run is gone, as a KILL leaves them, is removed,
# printing "scratch <folder>". It reports, on stderr and removing none, each
# container or volume of the project that is none of its names, and each
# throwaway worktree of vibes it finds left, and ends with the store's size
# against its cap.
#
# With DRY_RUN set to anything not empty it prints what it would remove, and
# removes nothing. A dry run counts every seed tree that a volume it would
# remove names as in use. A name that can't be removed is reported by
# scripts/instance, and the exit status is 1 at the end, after the others.
#
# Usage: DRY_RUN=<any> prune-gone-checkout-instances.sh
#
# Guides: languages/SH

set -eu

HERE=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
readonly HERE
# Instance's command line, the one way to Docker; a seam for the tests.
readonly INSTANCE_CLI="${INSTANCE_CLI:-${HERE}/../instance}"
# Where the shared instance mounts the store, and its Python.
readonly STORE='/store'
readonly PYTHON='/opt/solibre-python/bin/python'

INSTANCE_SCRIPTS=${HERE}/..
# shellcheck source=scripts/lib/docker-names.sh
. "${HERE}/../lib/docker-names.sh"
# shellcheck source=scripts/lib/time-lines-for-sh.sh
. "${HERE}/../lib/time-lines-for-sh.sh"
# shellcheck source=scripts/lib/remove-what-a-run-made.sh
. "${HERE}/../lib/remove-what-a-run-made.sh"

die() {
  printf 'prune-checkouts: %s\n' "$1" >&2
  script_log_reason "$1"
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

# Prints the checkout name of each worktree folder given, one a line on
# stdin. Fails when the name can't be formed for a folder, so that no live
# name is ever missed.
live_names() {
  while IFS= read -r _live_path; do
    [ -n "${_live_path}" ] || continue
    instance_checkout_name "${_live_path}" || return 1
  done
}

# Prints the extended regular expression of a checkout instance's names.
checkout_pattern() {
  instance_patterns | sed -n 's/^checkout //p'
}

# Succeeds when a folder is the top of a git worktree.
is_worktree_top() {
  _top_found=$(git -C "$1" rev-parse --show-toplevel 2>/dev/null) || return 1
  [ "$(CDPATH='' cd -- "${_top_found}" && pwd -P)" = "$(CDPATH='' cd -- "$1" && pwd -P)" ]
}

# Succeeds when an instance is live: the name is its checkout name, the
# label its folder, which may be empty.
# Arguments:
#   The checkout name, the label.
is_live() {
  if [ -z "$2" ]; then
    printf '%s\n' "${live}" | grep -qxF -- "$1"
    return
  fi
  [ -d "$2" ] || return 1
  is_worktree_top "$2" || return 1
  # A gate's checkout in the environment would name another root.
  _live_context=$(
    unset VIBES_GATE_CHECKOUT
    instance_context "$2"
  ) || return 1
  [ "$(printf '%s\n' "${_live_context}" | sed -n 2p)" = "$1" ]
}

# Reads the project's names, one "<kind> <name> <label>" a line, on stdin and
# prints those that are checkout instances' and not live, as "<kind> <name>".
# Names that have a live thing beside them are kept.
orphans() {
  _orphans_all=$(cat)
  _orphans_keep=$(printf '%s\n' "${_orphans_all}" | while read -r _o_kind _o_name _o_label; do
    _o_check=${_o_name#"${NAME_PREFIX}-"}
    printf '%s\n' "${_o_name}" | grep -qE "${checkout_re}" || continue
    if is_live "${_o_check}" "${_o_label}"; then
      printf '%s\n' "${_o_name}"
    fi
  done)
  printf '%s\n' "${_orphans_all}" | while read -r _o_kind _o_name _o_label; do
    printf '%s\n' "${_o_name}" | grep -qE "${checkout_re}" || continue
    if printf '%s\n' "${_orphans_keep}" | grep -qxF -- "${_o_name}"; then
      continue
    fi
    printf '%s %s\n' "${_o_kind}" "${_o_name}"
  done
}

# Reads the project's names, one "<kind> <name> <label>" a line, on stdin and
# prints "<name> <label>" for each checkout instance that is live by its
# label, sorted once: the checkouts of any clone, which this repository's
# worktree list doesn't know (two-instances R31).
live_labelled() {
  while read -r _l_kind _l_name _l_label; do
    [ -n "${_l_label}" ] || continue
    printf '%s\n' "${_l_name}" | grep -qE "${checkout_re}" || continue
    if is_live "${_l_name#"${NAME_PREFIX}-"}" "${_l_label}"; then
      printf '%s %s\n' "${_l_name}" "${_l_label}"
    fi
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
      if ! _pins_line=$(sh "${HERE}/../lib/vendor-folder-names.sh" "${_pins_get%/get.sh}" 2>/dev/null); then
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

# Prints the vendor folders the running steps of each checkout container read
# on stdin, as "<name>" a line, see. Fails when an instance can't say.
running_folders() {
  while IFS= read -r _running_name; do
    [ -n "${_running_name}" ] || continue
    "${INSTANCE_CLI}" vendor-in-use "${_running_name#"${NAME_PREFIX}-"}" \
      || return 1
  done
}

# Runs the store's tool in the shared instance, which has the store writable.
# The arguments are the tool's.
store_tool() {
  "${INSTANCE_CLI}" shared tools -- \
    "${PYTHON}" -m tools.store --store "${STORE}" "$@"
}

# Removes the vendor folders no live checkout of any clone pins and no
# running step sees, through the store's tool, which removes each under the
# lock a fill of it takes; with DRY_RUN, it only prints them. Without the pins
# of every live checkout and the folders of the running steps it removes none,
# which it says on stderr, and fails.
prune_vendor() {
  _vendor_keep=$(printf '%s\n%s\n' "${paths}" "${labelled_paths}" \
    | awk 'NF && !seen[$0]++' | live_pins) || return 1
  _vendor_running=$(printf '%s\n' "${containers}" | running_folders) || {
    printf "prune-checkouts: cannot list the running steps' vendor folders, so no vendor folder is removed\n" >&2
    return 1
  }
  set -- vendor prune
  [ -z "${DRY_RUN:-}" ] || set -- "$@" --dry-run
  _vendor_names=$(printf '%s\n%s\n' "${_vendor_keep}" "${_vendor_running}" | sed '/^$/d' | LC_ALL=C sort -u)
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
# checkout of any clone, and the keys only those held (shared-tidy-cache R5),
# printing "tidy-cache owner <owner>" for each; with DRY_RUN, it only prints.
prune_tidy_cache() {
  _tidy_owners=main
  _tidy_names=$(printf '%s\n%s\n' "${live}" "${labelled_names}" | awk 'NF && !seen[$0]++')
  for _tidy_name in ${_tidy_names}; do
    _tidy_owners="${_tidy_owners} ${_tidy_name}"
  done
  # The owner names hold no space.
  # shellcheck disable=SC2086
  "${INSTANCE_CLI}" shared scripts -- \
    env "TIDY_CACHE=${STORE}/tidy-cache" "DRY_RUN=${DRY_RUN:-}" \
    sh scripts/lib/clang-tidy-cache-owners.sh keep ${_tidy_owners}
}

# Succeeds when the run that made a scratch folder still runs: its pid, from
# the folder's name, is alive, and, when the folder kept its start time, ps
# gives that pid the same start, so a reused pid counts as gone.
# Arguments:
#   The folder.
run_alive() {
  _alive_pid=${1##*/solibre-run.}
  _alive_pid=${_alive_pid%%.*}
  case "${_alive_pid}" in
    '' | *[!0-9]*) return 1 ;;
    *) ;;
  esac
  kill -0 "${_alive_pid}" 2>/dev/null || return 1
  [ -s "$1/.owner-start" ] || return 0
  [ "$(LC_ALL=C ps -o lstart= -p "${_alive_pid}" 2>/dev/null)" \
    = "$(cat -- "$1/.owner-start")" ]
}

# Removes the scratch folders under TMPDIR of runs that are gone, as a KILL
# leaves them, printing "scratch <folder>" for each; with DRY_RUN, it only
# prints. This run's own folder is alive, so it stays.
prune_scratch() {
  for _scratch_dir in "${TMPDIR:-/tmp}"/solibre-run.*; do
    [ -d "${_scratch_dir}" ] || continue
    run_alive "${_scratch_dir}" && continue
    printf 'scratch %s\n' "${_scratch_dir}"
    [ -n "${DRY_RUN:-}" ] || cleanup_remove "${_scratch_dir}"
  done
}

# Prints "store <y> GB of <cap> GB", the size of the store's entries against
# the cap, through the store's tool.
print_store_size() {
  "${INSTANCE_CLI}" shared tools -- \
    env ${SOLIBRE_STORE_CAP_GB+"SOLIBRE_STORE_CAP_GB=${SOLIBRE_STORE_CAP_GB}"} \
    "${PYTHON}" -m tools.store --store "${STORE}" size
}

# Prints "prune-checkouts: unknown <kind> <name>" on stderr for each
# "<kind> <name> <label>" read from stdin whose name starts the project's name
# but is none of its names, sorted. Nothing is removed: a naming bug then
# shows when anyone prunes, rather than as disk use.
report_unknown() {
  _unknown_known=$(instance_patterns | sed 's/^[a-z]* //' | paste -sd'|' -)
  while read -r _unknown_kind _unknown_name _unknown_label; do
    case "${_unknown_name}" in
      "${NAME_PREFIX}-"*) ;;
      *) continue ;;
    esac
    printf '%s\n' "${_unknown_name}" | grep -qE "${_unknown_known}" && continue
    printf 'prune-checkouts: unknown %s %s\n' "${_unknown_kind}" "${_unknown_name}"
  done | LC_ALL=C sort -u >&2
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

# Prints the names of the checkout instances' containers among the
# "<kind> <name> <label>" lines read from stdin, one a line.
checkout_containers() {
  while read -r _containers_kind _containers_name _containers_label; do
    [ "${_containers_kind}" = container ] || continue
    printf '%s\n' "${_containers_name}" | grep -E "${checkout_re}" || true
  done
}

# Removes each name of the "<kind> <name>" lines in ${doomed}, once, through
# the instance's command line, unless DRY_RUN is set. A failure is remembered
# in "${failed}", a file, for the status at the end.
remove_orphans() {
  [ -z "${DRY_RUN:-}" ] || return 0
  printf '%s\n' "${doomed}" | sed -n 's/^[a-z]* //p' | LC_ALL=C sort -u \
    | while IFS= read -r _remove_name; do
      [ -n "${_remove_name}" ] || continue
      "${INSTANCE_CLI}" remove-checkout "${_remove_name#"${NAME_PREFIX}-"}" \
        || touch "${failed}"
    done
}

main() {
  paths=$(live_paths) || die 'cannot list the worktrees'
  live=$(printf '%s\n' "${paths}" | live_names) \
    || die 'cannot list the worktrees'
  checkout_re=$(checkout_pattern)
  listing=$("${INSTANCE_CLI}" project-names) \
    || die 'cannot list the Docker names'
  labelled=$(printf '%s\n' "${listing}" | live_labelled)
  labelled_paths=$(printf '%s\n' "${labelled}" | sed 's/^[^ ]* //')
  labelled_names=$(printf '%s\n' "${labelled}" | sed 's/ .*//' \
    | sed "s/^${NAME_PREFIX}-//")
  # The scratch folder, made below, holds the failure flag.
  failed="${CLEANUP_DIR}/failed"
  doomed=$(printf '%s\n' "${listing}" | orphans)
  # Containers first, then volumes, each sorted.
  printf '%s\n' "${doomed}" | grep '^container ' | LC_ALL=C sort -u || true
  printf '%s\n' "${doomed}" | grep '^volume ' | LC_ALL=C sort -u || true
  remove_orphans
  if [ -z "${DRY_RUN:-}" ]; then
    "${INSTANCE_CLI}" collect-images || touch "${failed}"
  fi
  containers=$(printf '%s\n' "${listing}" | checkout_containers)
  "${INSTANCE_CLI}" prune-seeds ${DRY_RUN:+--dry-run} || touch "${failed}"
  prune_vendor || touch "${failed}"
  prune_tidy_cache || touch "${failed}"
  prune_scratch
  printf '%s\n' "${listing}" | report_unknown
  printf '%s\n' "${paths}" | report_throwaway
  print_store_size || touch "${failed}"
  [ ! -e "${failed}" ] \
    || script_fail 'something could not be removed: see the lines above'
}

# The cleanup is this shell's, not the subshell of run_timed's, so an end of
# the script by a signal removes the scratch folder.
cleanup_init
# shellcheck source=scripts/lib/script-log.sh
. "$(dirname -- "$0")/../lib/script-log.sh"
script_log_start "$@"
run_timed prune-checkouts main "$@"
