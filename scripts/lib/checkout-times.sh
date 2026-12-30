# shellcheck shell=bash
#
# Copies file times from a checkout, so make in a tree whose files are all
# new (a gate copy, a child worktree) keys again only what differs from what
# that checkout's build made: copy_times, and take_parent_times for a child.
#
# When:    whenever a script below needs it; never run alone by a person.
# How:     sourced.
# Used by: scripts/on-commit/gate.bash (a gate copy's and a child's times) and
#          scripts/on-audit/audit.bash (an audit child's, before its steps).
#
# Needs scripts/lib/docker-names.sh sourced, for instance_context.
#
# Usage: . scripts/lib/checkout-times.sh
#
# Guides: languages/BASH

# Gives each file named the access and change times of the file of the same
# path in a folder, as touch -r does, but in one process: one touch a file
# cost seconds over every tracked file. Arguments: the folder, then the paths.
copy_times() {
  local from="$1"
  shift
  (($# > 0)) || return 0
  printf '%s\0' "$@" | FROM="${from}" perl -MTime::HiRes=stat,utime -0 -ne '
    chomp;
    my @from = stat("$ENV{FROM}/$_") or die "copy_times: $ENV{FROM}/$_: $!\n";
    utime($from[8], $from[9], $_) or die "copy_times: $_: $!\n";
  '
}

# In a child worktree (an audit, check-all or base), gives each tracked file
# the time it has in the parent checkout when it holds what the parent holds
# there: the parent's index has the same blob and the parent's file has not
# changed since it was staged. A child's steps see the parent's build tree
# under its own files (two-instances R14, R43), and vibes makes each child
# afresh with `git worktree add`, so every file was new and make keyed every
# unit again: an audit's test pass spent 6.8 minutes finding that all 399 of
# its programs had passed before (process audit, 2026-12-28). With the
# parent's times, make keys again only what is newer than its key in the
# parent's build tree, as it would in the parent: what that build made from
# a file whose time this copies, it made from the same content. An audit
# also keeps its view between audits (take_audit_view_times). Run from the
# top of the worktree; anywhere else it does nothing. It runs once a tree:
# the audit's gate step, which opens a run of its own, finds the times taken.
# Globals:
#   VIBES_GATE_CHECKOUT (optional), PARENT_TIMES_TAKEN (set, exported)
take_parent_times() {
  [[ -z "${VIBES_GATE_CHECKOUT:-}" && "${PARENT_TIMES_TAKEN:-}" != "${PWD}" ]] \
    || return 0
  local -a ctx=()
  mapfile -t ctx < <(instance_context "${PWD}")
  ((${#ctx[@]} == 4)) || return 0
  case "${ctx[2]}" in
    audit | check-all | base) ;;
    *) return 0 ;;
  esac
  local parent="${ctx[0]}"
  find_parent_same "${parent}"
  if [[ "${ctx[2]}" == audit ]]; then
    take_audit_view_times "${parent}/${AUDIT_VIEW_RECORD}" || return 1
  fi
  copy_times "${parent}" ${PARENT_SAME[@]+"${PARENT_SAME[@]}"} || return 1
  export PARENT_TIMES_TAKEN="${PWD}"
}

# Finds the tree's tracked files and their blobs, and those that hold what the
# parent checkout holds: the parent's index has the same blob and neither
# file has changed since it was staged. A file changed in the tree holds no
# blob, so its blob is "changed".
# Globals:
#   TREE_BLOBS, PARENT_SAME (set)
# Arguments:
#   The parent checkout.
find_parent_same() {
  local parent="$1" path hash entry
  local -A changed=() staged=() edited=()
  declare -gA TREE_BLOBS=()
  PARENT_SAME=()
  # No optional locks: the parent's own git commands may be running.
  while IFS= read -r -d '' path; do
    changed[${path}]=1
  done < <(git --no-optional-locks -C "${parent}" diff -z --name-only --no-renames)
  while IFS= read -r -d '' path; do
    edited[${path}]=1
  done < <(git --no-optional-locks diff -z --name-only --no-renames)
  # Each entry is "<mode> <hash> <stage>\t<path>".
  while IFS= read -r -d '' entry; do
    hash="${entry#* }"
    staged[${entry#*$'\t'}]="${hash%% *}"
  done < <(git --no-optional-locks -C "${parent}" ls-files -s -z)
  while IFS= read -r -d '' entry; do
    path="${entry#*$'\t'}"
    hash="${entry#* }"
    hash="${hash%% *}"
    [[ -z "${edited[${path}]+set}" ]] || hash=changed
    TREE_BLOBS[${path}]="${hash}"
    [[ -z "${changed[${path}]+set}" && "${staged[${path}]:-}" == "${hash}" &&
      -f "${parent}/${path}" && ! -L "${parent}/${path}" ]] || continue
    PARENT_SAME+=("${path}")
  done < <(git ls-files -s -z)
}

# The record, in an audit's parent checkout, of what its audit view was built
# from: a "<blob> <path>" entry, NUL ended, for each file of the last audit's
# tree, with "changed" for the blob of a file that some of the view's objects
# may have been built from other content of.
AUDIT_VIEW_RECORD=build/audit-view-sources
# The most files that may differ from the record for the view to be kept.
# Past it the view starts empty: a task's first audit differs from the last
# task's by thousands of files, so it would key nearly every unit again
# anyway, and a file marked changed has its includers keyed again at every
# audit until the view starts empty.
AUDIT_VIEW_MOST_CHANGED=300

# Keeps an audit's view between audits. vibes makes the audit's worktree
# afresh for each audit, and the view used to be emptied with it, so each
# audit keyed again every unit that changed since the parent's own build
# last ran its tests: in a vibe, nearly all of them, 5.5 minutes for each of
# the two test passes, with nothing to compile and no test to run (files-app,
# 2026-12-29). The view is kept when a record exists and at most
# AUDIT_VIEW_MOST_CHANGED of the tree's files differ from it; a file then
# takes the parent's time only when it also holds what the record says, and
# the record left marks each file that differs changed, which holds however
# the audit ends, as the view may keep objects built from its content
# before. Otherwise the view starts empty, and the record goes until the run
# has emptied it (keep_audit_view_record): what a view emptied first holds
# was all built from this tree.
# Globals:
#   TREE_BLOBS, PARENT_SAME (read and changed), AUDIT_VIEW_MOST_CHANGED,
#   INSTANCE_KEEP_VIEW (set, exported, when the view is kept)
# Arguments:
#   The record.
take_audit_view_times() {
  local record="$1" hash path differ=0
  local -A recorded=()
  if [[ -f "${record}" ]]; then
    while IFS=' ' read -r -d '' hash path; do
      recorded[${path}]="${hash}"
    done <"${record}"
  fi
  for path in "${!TREE_BLOBS[@]}"; do
    [[ "${recorded[${path}]:-}" == "${TREE_BLOBS[${path}]}" ]] || differ=$((differ + 1))
  done
  mkdir -p -- "${record%/*}" || return 1
  if [[ ! -f "${record}" ]] || ((differ > AUDIT_VIEW_MOST_CHANGED)); then
    rm -f -- "${record}" || return 1
    write_tree_record "${record}.new"
    return
  fi
  local -a kept=()
  for path in ${PARENT_SAME[@]+"${PARENT_SAME[@]}"}; do
    [[ "${recorded[${path}]:-}" != "${TREE_BLOBS[${path}]}" ]] || kept+=("${path}")
  done
  PARENT_SAME=(${kept[@]+"${kept[@]}"})
  # A file the record lacks is marked too: an audit before the last may have
  # built from other content of it, before the last audit's tree dropped it.
  for path in "${!TREE_BLOBS[@]}"; do
    [[ "${recorded[${path}]:-}" == "${TREE_BLOBS[${path}]}" ]] \
      || TREE_BLOBS[${path}]=changed
  done
  write_tree_record "${record}.new" && mv -- "${record}.new" "${record}" || return 1
  export INSTANCE_KEEP_VIEW=1
}

# Writes the tree's record of blobs (AUDIT_VIEW_RECORD's form).
# Globals:
#   TREE_BLOBS
# Arguments:
#   The file.
write_tree_record() {
  local path
  for path in "${!TREE_BLOBS[@]}"; do
    printf '%s %s\0' "${TREE_BLOBS[${path}]}" "${path}"
  done >"$1"
}

# Leaves an audit's record of its tree once its run has opened the audit
# view, emptied, when take_audit_view_times did not keep it.
# Globals:
#   AUDIT_VIEW_RECORD
keep_audit_view_record() {
  local -a ctx=()
  mapfile -t ctx < <(instance_context "${PWD}")
  ((${#ctx[@]} == 4)) && [[ "${ctx[2]}" == audit ]] || return 0
  local record="${ctx[0]}/${AUDIT_VIEW_RECORD}"
  [[ ! -f "${record}.new" ]] || mv -- "${record}.new" "${record}"
}
