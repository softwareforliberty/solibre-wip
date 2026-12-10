# The audit at lower priority (gate-speed-3 R21, R22, R23, R32): its front
# starts its body below it, and its timed checks run through the front.
#
# The audit's functions run against stand-ins for Instance's library and for
# start-priority.sh's `launch` and `run`, which log what they are given. Each
# case exports the variables for them.

# shellcheck disable=SC2030,SC2031

bats_require_minimum_version 1.5.0

setup() {
  work="$(mktemp -d)"
  export LOG="${work}/log"
  : >"${LOG}"
  audit="${BATS_TEST_DIRNAME}/../../scripts/audit"
  # Sourced after the audit, as the audit's own tests do.
  cat >"${work}/run.sh" <<'RUN'
source "$1"
log() { echo "$*" >>"${LOG}"; }
start_priority::launch() {
  log "launch $*"
  [[ -z "${LAUNCH_ENV:-}" ]] || log "weight-in-front ${SOLIBRE_RUN_WEIGHT-unset}"
  return "${LAUNCH_STATUS:-0}"
}
start_priority::run() {
  log "run $*"
  echo "out of $1"
  echo "err of $1" >&2
  return "${RUN_STATUS:-0}"
}
instance::run_weight() {
  log "weight $1"
  [[ "${WEIGHT_FAILS:-}" != "$1" ]]
}
shift
"$@"
RUN
}

teardown() {
  rm -rf -- "${work}"
}

audit_function() {
  run --separate-stderr bash "${work}/run.sh" "${audit}" "$@"
}

# Covers: gate-speed-3 R21, R22
@test "without the body's word, main is the front: it launches the body at niceness 10 with weight 10 and exits with its status" {
  export LAUNCH_STATUS=3 LAUNCH_ENV=1
  unset SOLIBRE_RUN_WEIGHT
  audit_function main

  [[ "${status}" -eq 3 ]]
  [[ "$(<"${LOG}")" == "launch 10 -- env SOLIBRE_RUN_WEIGHT=10 "*" --start-priority-body
weight-in-front unset" ]]
}

# Covers: gate-speed-3 R21
@test "the front passes its own arguments to the body, ahead of the folder launch adds" {
  audit_function main --one two

  [[ "$(<"${LOG}")" == *" --start-priority-body --one two" ]]
}

# Covers: gate-speed-3 R21
@test "the front runs the audit file it was started as, with the bash that runs it" {
  # shellcheck disable=SC2016 # The audit's own text.
  run grep -c '"${BASH}" "${0}"' "${audit}"
  [[ "${output}" -eq 1 ]]
}

# Covers: gate-speed-3 R21, R22
@test "the constants are niceness 10, weight 10 and the default weight 100" {
  run grep -E '^readonly (AUDIT_NICENESS|AUDIT_CPU_WEIGHT|DEFAULT_CPU_WEIGHT)=' \
    "${audit}"
  [[ "${lines[0]}" == "readonly AUDIT_NICENESS=10" ]]
  [[ "${lines[1]}" == "readonly AUDIT_CPU_WEIGHT=10" ]]
  [[ "${lines[2]}" == "readonly DEFAULT_CPU_WEIGHT=100" ]]
}

# Covers: gate-speed-3 R21
@test "the body keeps the folder, the last word, in START_PRIORITY_DIR, not exported" {
  cat >"${work}/body.sh" <<'RUN'
source "$1"
shift
body_folder "$@"
echo "dir: ${START_PRIORITY_DIR}"
env | grep -c '^START_PRIORITY_DIR=' || true
RUN
  run bash "${work}/body.sh" "${audit}" --a /the/folder

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "dir: /the/folder
0" ]]
}

# Covers: gate-speed-3 R21
@test "the body's folder is not exported" {
  run grep -c 'export START_PRIORITY_DIR' "${audit}"
  [[ "${output}" -eq 0 ]]
}

# Covers: gate-speed-3 R32, R22
@test "at_start_priority sets 100, runs the command through the front, then sets 10" {
  audit_function at_start_priority some-command --arg

  [[ "${status}" -eq 0 ]]
  [[ "$(<"${LOG}")" == "weight 100
run some-command --arg
weight 10" ]]
  [[ "${output}" == "out of some-command" ]]
  [[ "${stderr}" == "err of some-command" ]]
}

# Covers: gate-speed-3 R32, R22
@test "at_start_priority sets 10 again after the command fails and ends with its status" {
  export RUN_STATUS=7
  audit_function at_start_priority some-command

  [[ "${status}" -eq 7 ]]
  [[ "$(<"${LOG}")" == "weight 100
run some-command
weight 10" ]]
}

# Covers: gate-speed-3 R32
@test "at_start_priority fails with 1, running nothing, when weight 100 can't be set" {
  export WEIGHT_FAILS=100
  audit_function at_start_priority some-command

  [[ "${status}" -eq 1 ]]
  [[ "$(<"${LOG}")" == "weight 100" ]]
}

# Covers: gate-speed-3 R32
@test "at_start_priority fails with 1 when weight 10 can't be set after a pass" {
  export WEIGHT_FAILS=10
  audit_function at_start_priority some-command

  [[ "${status}" -eq 1 ]]
}

# Covers: gate-speed-3 R32
@test "at_start_priority keeps the command's status when weight 10 can't be set after a failure" {
  export WEIGHT_FAILS=10 RUN_STATUS=7
  audit_function at_start_priority some-command

  [[ "${status}" -eq 7 ]]
}

# Covers: gate-speed-3 R32
@test "the smoke test and the text area speed run through at_start_priority" {
  run grep -E "at_start_priority" "${audit}"
  [[ "${output}" == *"check 'smoke test' at_start_priority scripts/smoke-test.sh"* ]]
  # shellcheck disable=SC2016 # The audit's own text.
  [[ "${output}" == *'at_start_priority "${INSTANCE_CLI}" step make -- make -s _text-area-speed'* ]]
}

# Covers: gate-speed-3 R32
@test "text area speed puts only the command's stdout in RESULTS; its stderr stays out" {
  results="${work}/results"
  : >"${results}"
  cat >"${work}/speed.sh" <<'RUN'
source "$1"
RESULTS="$2"
at_start_priority() { echo "figure"; echo "time line" >&2; }
text_area_speed
RUN
  run --separate-stderr bash "${work}/speed.sh" "${audit}" "${results}"

  [[ "${status}" -eq 0 ]]
  [[ "$(<"${results}")" == figure ]]
  [[ "${stderr}" == "time line" ]]
}

# Covers: gate-speed-3 R23
@test "scripts/check names no weight: its run never sets SOLIBRE_RUN_WEIGHT or niceness" {
  run grep -nE 'SOLIBRE_RUN_WEIGHT|run_weight|--weight|nice ' \
    "${BATS_TEST_DIRNAME}/../../scripts/check"
  [[ "${status}" -eq 1 ]]
}
