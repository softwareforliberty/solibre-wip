# Which tests of a bats file a run runs, when the gate splits the file into
# shards that run at once, each in a container of its own (gate-speed R11):
# with BATS_SHARD=k/N, every Nth test from the kth. With it unset or empty,
# every test runs.

# Skips the test running when it is in another shard, and fails when
# BATS_SHARD is not k/N with k from 1 to N. Call it first in setup.
skip_outside_shard() {
  [[ -n "${BATS_SHARD:-}" ]] || return 0
  if [[ ! "${BATS_SHARD}" =~ ^([1-9][0-9]*)/([1-9][0-9]*)$ ]] \
    || ((BASH_REMATCH[1] > BASH_REMATCH[2])); then
    printf 'BATS_SHARD is %s, not k/N with k from 1 to N\n' "${BATS_SHARD}" >&2
    return 1
  fi
  local shard=$(((BATS_TEST_NUMBER - 1) % BASH_REMATCH[2] + 1))
  ((shard == BASH_REMATCH[1])) || skip "in shard ${shard} of ${BASH_REMATCH[2]}"
}
