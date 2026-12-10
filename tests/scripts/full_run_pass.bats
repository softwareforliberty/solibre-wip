# The full-run pass component: scripts/full-run-pass.sh owns a clean checkout's
# tree and the store entry that says a full run passed every check on it.

bats_require_minimum_version 1.5.0

# Covers: gate-speed-3 R18
@test "only scripts/check and scripts/audit source full-run-pass.sh" {
  # The tests run in a step, where there is no git: search the files.
  run grep -rlE '(^|[;&|[:space:]])(source|\.)[[:space:]].*full-run-pass\.sh' \
    Makefile scripts tests tools docker \
    --exclude=audit --exclude=check --exclude=full-run-pass.sh \
    --exclude=full_run_pass.bats

  # grep finds nothing, status 1, when no other file sources it.
  [[ "${status}" -eq 1 ]]
  [[ -z "${output}" ]]
}
