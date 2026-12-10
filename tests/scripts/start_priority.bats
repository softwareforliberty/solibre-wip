# The start priority component: scripts/start-priority.sh runs a command at its
# front's niceness on behalf of a body started below it, and ends the body, the
# server and every served command on every exit.

bats_require_minimum_version 1.5.0

# Covers: gate-speed-3 R21
@test "only scripts/audit sources start-priority.sh" {
  # The tests run in a step, where there is no git: search the files.
  run grep -rlE '(^|[;&|[:space:]])(source|\.)[[:space:]].*start-priority\.sh' \
    Makefile scripts tests tools docker \
    --exclude=audit --exclude=start_priority.bats

  # grep finds nothing, status 1, when no other file sources it.
  [[ "${status}" -eq 1 ]]
  [[ -z "${output}" ]]
}
