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
# The gate view's record and mark, in the same checkout, which
# scripts/on-commit/lib/run.bash keeps: while the mark is there and no gate
# copy's run holds the view, the gate view holds what the record says.
GATE_VIEW_RECORD=build/gate-copy-sources
GATE_VIEW_MARK=build/gate-copy-view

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
# before. Otherwise the view starts empty, or from the gate view
# (plan_gate_view_start), and the record goes until the run has opened it
# (keep_audit_view_record): what a view emptied first holds was all built
# from this tree.
# Globals:
#   TREE_BLOBS, PARENT_SAME (read and changed), AUDIT_VIEW_MOST_CHANGED,
#   INSTANCE_KEEP_VIEW (set, exported, when the view is kept)
# Arguments:
#   The record.
take_audit_view_times() {
  local record="$1"
  read_view_record "${record}"
  mkdir -p -- "${record%/*}" || return 1
  if [[ ! -f "${record}" ]] || (($(count_unlike_record) > AUDIT_VIEW_MOST_CHANGED)); then
    rm -f -- "${record}" || return 1
    write_tree_record "${record}.new" || return 1
    plan_gate_view_start "${record}"
    return
  fi
  narrow_to_record
  write_tree_record "${record}.new" && mv -- "${record}.new" "${record}" || return 1
  export INSTANCE_KEEP_VIEW=1
}

# Reads a record of blobs (AUDIT_VIEW_RECORD's form) into RECORDED, which is
# left empty when there is no such file.
# Globals:
#   RECORDED (set)
# Arguments:
#   The record.
read_view_record() {
  local hash path
  declare -gA RECORDED=()
  [[ -f "$1" ]] || return 0
  while IFS=' ' read -r -d '' hash path; do
    RECORDED[${path}]="${hash}"
  done <"$1"
}

# Prints how many of the tree's files hold other content than RECORDED says.
# Globals:
#   TREE_BLOBS, RECORDED
count_unlike_record() {
  local path differ=0
  for path in "${!TREE_BLOBS[@]}"; do
    [[ "${RECORDED[${path}]:-}" == "${TREE_BLOBS[${path}]}" ]] || differ=$((differ + 1))
  done
  printf '%s\n' "${differ}"
}

# Keeps, of the files that may take the parent's times, those that also hold
# what RECORDED says the view was built from, and marks each file of the tree
# unlike it changed. A file the record lacks is marked too: an audit before
# the last may have built from other content of it, before the last audit's
# tree dropped it.
# Globals:
#   TREE_BLOBS, PARENT_SAME (read and changed), RECORDED
narrow_to_record() {
  local path
  local -a kept=()
  for path in ${PARENT_SAME[@]+"${PARENT_SAME[@]}"}; do
    [[ "${RECORDED[${path}]:-}" != "${TREE_BLOBS[${path}]}" ]] || kept+=("${path}")
  done
  PARENT_SAME=(${kept[@]+"${kept[@]}"})
  for path in "${!TREE_BLOBS[@]}"; do
    [[ "${RECORDED[${path}]:-}" == "${TREE_BLOBS[${path}]}" ]] \
      || TREE_BLOBS[${path}]=changed
  done
}

# Plans, for an audit view that would start empty, to start it from the gate
# view instead: a vibe's last handoff gate built it from nearly the audit's
# tree, and an empty view made a task's first audit key again every test unit
# that changed since the parent's own build, about 5.5 minutes for each of its
# two test passes. When the gate view is marked and its record differs from
# the tree by at most AUDIT_VIEW_MOST_CHANGED files, the files take the
# parent's times only where they hold what the gate view was built from, and
# the view's record for that start waits beside the one for an empty start.
# Either holds: fewer files with the parent's times only builds more. The run
# copies the view once open, if the gate view still holds what this read
# (keep_audit_view_record). The gate's record is read from a copy, so the
# hash checked then is of what this read.
# Globals:
#   TREE_BLOBS, PARENT_SAME (read and changed), RECORDED (set),
#   AUDIT_VIEW_MOST_CHANGED, GATE_VIEW_RECORD, GATE_VIEW_MARK,
#   AUDIT_VIEW_GATE_RECORD (set, exported, when planned)
# Arguments:
#   The audit view's record, in build/ beside the gate view's.
plan_gate_view_start() {
  local record="$1" parent="${1%/"${AUDIT_VIEW_RECORD}"}" seen hash
  seen="${record}.gate"
  [[ -f "${parent}/${GATE_VIEW_MARK}" ]] || return 0
  cp -- "${parent}/${GATE_VIEW_RECORD}" "${seen}" 2>/dev/null || return 0
  hash="$(git hash-object --no-filters -- "${seen}")" || return 0
  read_view_record "${seen}"
  (($(count_unlike_record) <= AUDIT_VIEW_MOST_CHANGED)) || return 0
  narrow_to_record
  write_tree_record "${record}.seed" || return 1
  export AUDIT_VIEW_GATE_RECORD="${hash}"
}

# Succeeds when the gate view holds what a gate record of this hash says: the
# record is that one and the view is marked. Run while the gate view is held,
# with the hash first, so a gate copy's run that starts meanwhile, which takes
# the mark away before it changes the record, is seen.
# Globals:
#   GATE_VIEW_RECORD, GATE_VIEW_MARK
# Arguments:
#   The checkout, the record's hash.
gate_view_holds_record() {
  local now
  now="$(git hash-object --no-filters -- "$1/${GATE_VIEW_RECORD}" 2>/dev/null)" \
    && [[ "${now}" == "$2" && -f "$1/${GATE_VIEW_MARK}" ]]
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
# view, when take_audit_view_times did not keep it. When it planned to start
# the view from the gate view (plan_gate_view_start), the view, opened empty,
# takes a copy of the gate view first, if the gate view still holds what was
# planned from and no gate copy's run holds it now; the record left is the
# one for the start the view had.
# Globals:
#   AUDIT_VIEW_RECORD, AUDIT_VIEW_GATE_RECORD (optional, unset)
keep_audit_view_record() {
  local -a ctx=()
  mapfile -t ctx < <(instance_context "${PWD}")
  ((${#ctx[@]} == 4)) && [[ "${ctx[2]}" == audit ]] || return 0
  local record="${ctx[0]}/${AUDIT_VIEW_RECORD}" hash="${AUDIT_VIEW_GATE_RECORD:-}"
  unset AUDIT_VIEW_GATE_RECORD
  rm -f -- "${record}.gate"
  if [[ -n "${hash}" && -f "${record}.seed" ]] \
    && instance::copy_view gate gate_view_holds_record "${ctx[0]}" "${hash}"; then
    printf 'the audit view starts from the gate view\n'
    mv -- "${record}.seed" "${record}" && rm -f -- "${record}.new"
    return
  fi
  rm -f -- "${record}.seed"
  [[ ! -f "${record}.new" ]] || mv -- "${record}.new" "${record}"
}
