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
# a file whose time this copies, it made from the same content. Run from the
# top of the worktree; anywhere else it does nothing.
# Globals:
#   VIBES_GATE_CHECKOUT (optional)
take_parent_times() {
  [[ -z "${VIBES_GATE_CHECKOUT:-}" ]] || return 0
  local -a ctx=()
  mapfile -t ctx < <(instance_context "${PWD}")
  ((${#ctx[@]} == 4)) || return 0
  case "${ctx[2]}" in
    audit | check-all | base) ;;
    *) return 0 ;;
  esac
  local parent="${ctx[0]}" path hash entry
  local -A changed=() staged=()
  # No optional locks: the parent's own git commands may be running.
  while IFS= read -r -d '' path; do
    changed[${path}]=1
  done < <(git --no-optional-locks -C "${parent}" diff -z --name-only --no-renames)
  # Each entry is "<mode> <hash> <stage>\t<path>".
  while IFS= read -r -d '' entry; do
    hash="${entry#* }"
    staged[${entry#*$'\t'}]="${hash%% *}"
  done < <(git --no-optional-locks -C "${parent}" ls-files -s -z)
  local -a same=()
  while IFS= read -r -d '' entry; do
    path="${entry#*$'\t'}"
    hash="${entry#* }"
    hash="${hash%% *}"
    [[ -z "${changed[${path}]+set}" && "${staged[${path}]:-}" == "${hash}" &&
      -f "${parent}/${path}" && ! -L "${parent}/${path}" ]] || continue
    same+=("${path}")
  done < <(git ls-files -s -z)
  copy_times "${parent}" ${same[@]+"${same[@]}"}
}
