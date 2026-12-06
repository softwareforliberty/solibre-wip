# Covers: step-log R12
#
# One reader for every producer: the time lines of step::timed, step::run,
# run_timed, step_timed, an Instance step's name and the Step sandbox's
# start line are each read by scripts/step-log and by step::live.
#
# The variables the support file's setup makes are read here.
# shellcheck disable=SC2154

bats_require_minimum_version 1.5.0

load instance_support

setup() {
  instance_setup
  sandbox=/usr/local/libexec/solibre/step-sandbox
  tl="${BATS_TEST_TMPDIR}/time-lines"
  timed="source '${PWD}/scripts/step-times.sh'"
}

# Checks scripts/step-log lists the named item and step::live indents each of
# the file's time lines.
# Arguments:
#   A word of the name the lines hold.
reads() {
  local name="$1" live
  run scripts/step-log "${tl}"
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"${name}"* ]]
  live="$(bash -c "${timed}; step::live" <"${tl}")"
  [[ "$(wc -l <"${tl}")" -ge 1 ]]
  [[ "$(wc -l <<<"${live}")" -eq "$(wc -l <"${tl}")" ]]
  [[ "${live}" == '  ['* ]]
}

@test "step::timed's lines are read" {
  bash -c "${timed}; step::timed a-check true" 2>"${tl}"
  reads a-check
}

@test "step::run's lines of a failed check, its end line ending in a colon, are read" {
  bash -c "${timed}; step::run bad-check sh -c 'echo out; exit 2'" \
    >"${tl}" || true
  grep -q 'failed (0 s):$' "${tl}"
  run scripts/step-log "${tl}"
  [[ "${output}" == 'took: 0 s bad-check' ]]
  run bash -c "${timed}; step::live" <"${tl}"
  [[ "${output}" != *out* ]]
}

@test "run_timed's lines are read" {
  printf '%s\n' ". '${PWD}/scripts/run-times.sh'" 'run_timed a-script true' \
    >"${BATS_TEST_TMPDIR}/s.sh"
  sh "${BATS_TEST_TMPDIR}/s.sh" 2>"${tl}"
  reads a-script
}

@test "step_timed's lines are read" {
  printf '%s\n' ". '${PWD}/scripts/run-times.sh'" 'step_timed an-inner false || true' \
    >"${BATS_TEST_TMPDIR}/s.sh"
  sh "${BATS_TEST_TMPDIR}/s.sh" 2>"${tl}"
  reads an-inner
}

@test "an Instance step's lines, as the sandbox is given them, are read" {
  have_shared
  container="$(instance_container "$(instance_context "${checkout}" | sed -n 2p)")"
  have_image
  have_volume "${container}" "${checkout}"
  have_container "${container}" true "${FAKE_TAG}" "${checkout}"
  run_inst 'instance::shared -- echo hi'
  [[ "${status}" -eq 0 ]]
  logged "exec ${container} ${sandbox} log " \
    | sed "s|^exec ${container} ${sandbox} log ||" >"${tl}"
  [[ "$(wc -l <"${tl}")" -eq 2 ]]
  reads ' shared echo hi'
}

@test "the sandbox's start line is read" {
  "${PWD}/docker/step-sandbox/step-sandbox" run --dry-run --run r1 \
    --kind plain --log-name 'step 1.2 3-4 make make build' \
    --log-at 1764928800 --log-zone 0 -- true | tail -n 1 >"${tl}"
  reads 'step 1.2 3-4 make make build'
}
