#!/usr/bin/env bash
#
# Task: removes what scripts/on-commit/gate.bash started for a throwaway tree
#
# Remove what scripts/on-commit/gate.bash started for a throwaway tree (two-instances R32):
# vibes runs it in its gate's copy and in rules-bite's, just before removing the
# copy, and bin/remove-worktree in each worktree the skills remove.
#
# In a gate copy (VIBES_GATE_CHECKOUT set) or a child worktree it empties the
# folder its run used in the checkout's work volume, but for the gate and audit
# views, which the next gate copy or audit may reuse, and removes nothing on
# Docker; the instance is the checkout's, which stays. In a linked worktree that
# is neither it drops the worktree's list from the clang-tidy cache and removes
# its instance, container and volume. In the main checkout, whose suffix is
# empty, or a copy that names itself as its checkout, it removes nothing. Docker
# is reached through scripts/instance alone.
#
# Usage: scripts/on-worktree-removal/remove-instance-and-views.bash
#
# Guides: languages/BASH

set -euo pipefail

# Where the shared instance mounts the store.
readonly STORE='/store'

# Runs scripts/instance, the one thing that empties or removes anything on
# Docker here; a seam for the tests.
instance_command() {
  scripts/instance "$@"
}

# Drops the worktree's list from the clang-tidy cache every checkout shares,
# the store's tidy-cache/ folder, and the keys only it held (shared-tidy-cache
# R4, shared-store R48), in the shared instance, which has the store writable.
# Arguments:
#   The worktree's suffix.
drop_tidy_owner() {
  instance_command shared scripts -- \
    env "TIDY_CACHE=${STORE}/tidy-cache" sh scripts/lib/clang-tidy-cache-owners.sh drop \
    "${1#-}" >/dev/null
}

# Succeeds in a child worktree, whose instance is its parent checkout's:
# docker-names.sh, which owns what maps a folder to an instance, says it is
# an audit, check-all or base tree.
is_child_worktree() {
  local kind
  # instance_context prints the root, the name, the kind, then the tree path.
  kind="$(
    INSTANCE_SCRIPTS=scripts
    # shellcheck source=scripts/lib/docker-names.sh
    . scripts/lib/docker-names.sh
    instance_context "${PWD}" | sed -n 3p
  )"
  [[ "${kind}" == audit || "${kind}" == check-all || "${kind}" == base ]]
}

main() {
  cd -- "$(git rev-parse --show-toplevel)"
  local own checkout=''
  own="$(sh scripts/lib/checkout-suffix.sh)"
  [[ -n "${own}" ]] \
    || script_skip 'the main checkout keeps its instance; nothing to remove'
  # A child worktree has no list or instance of its own to remove, and asking
  # the shared instance for one could build an image: it empties its view,
  # but for an audit's, which the next audit may reuse.
  if is_child_worktree; then
    script_log_note 'a child worktree: emptying its view in the parent'"'"'s volume,' \
      'unless it is the audit view'
    instance_command empty-view
    return
  fi
  if [[ -n "${VIBES_GATE_CHECKOUT:-}" ]]; then
    checkout="$(sh scripts/lib/checkout-suffix.sh "${VIBES_GATE_CHECKOUT}")"
    [[ "${own}" != "${checkout}" ]] \
      || script_skip 'the copy names itself as its checkout; nothing to remove'
    # A gate's copy lints for its checkout, so it has no list of its own.
    # The gate view is kept for the next copy; what --only and rules-bite's
    # copies built, in a view of their own (scripts/on-commit/gate.bash's
    # take_checkout_times), is emptied.
    script_log_note 'a gate copy: emptying the only/ view, keeping the gate view'
    INSTANCE_SIDE_RUN=1 instance_command empty-view
    return
  fi
  script_log_note "a linked worktree: removing its instance (suffix ${own})" \
    'and its clang-tidy cache list'
  drop_tidy_owner "${own}"
  instance_command remove
}

# Runs only when executed, so the tests can source the functions.
if [[ "${BASH_SOURCE[0]}" == "$0" ]]; then
  # shellcheck source=scripts/lib/script-log.sh
  . "$(dirname -- "$0")/../lib/script-log.sh"
  script_log_start --top "$@"
  main "$@"
fi
