# shellcheck shell=bash
#
# Task: checks that every rule's breach still applies to the code
#
# git apply --check of each patch in scripts/breaches/ against the tree the
# run checks. vibes' rules-bite refuses a commit whose breach no longer
# applies (STALE), but says so only after the gate's checks have all ended,
# minutes after git could have told (W77). This check says it within
# seconds, as a failure of the gate's own, so a builder sees it with the
# rest, and gate.bash --static or --only 'breaches apply' finds it before
# the commit. It leaves out rules-bite's own proofs (VIBES_RULES_BITE), which
# run with a breach applied, and rules-bite still checks the folders a
# breach adds to.
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH
# Gate check: breaches apply

# Fails, naming each and git's reason, when a breach no longer applies to the
# working tree: in a commit's run, the copy of what's staged.
breaches_apply() {
  local patch output status=0
  for patch in scripts/breaches/*.patch; do
    [[ -e "${patch}" ]] || continue
    if ! output="$(git apply --check -- "${patch}" 2>&1)"; then
      printf 'STALE %s: the breach no longer applies; move it to where the code went:\n%s\n' \
        "${patch}" "${output}"
      status=1
    fi
  done
  return "${status}"
}

# Checks every breach still applies, on the host, beside the other checks.
check_breaches_apply() {
  [[ -z "${VIBES_RULES_BITE:-}" ]] || return 0
  host_check 'breaches apply' breaches_apply
}
