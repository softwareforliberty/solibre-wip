# The lines the gate's scripts print before and after each step: the date and
# time it started, and the date and time it ended with its seconds, whether it
# passed or failed, and the run's slowest steps at the end.

bats_require_minimum_version 1.5.0

setup() {
  # shellcheck source=/dev/null
  source scripts/step-times.sh
  # A line's date and time, as `date '+%F %T'` prints them.
  stamp='\[[0-9]{4}-[0-9]{2}-[0-9]{2} [0-9]{2}:[0-9]{2}:[0-9]{2}\]'
}

# A step that takes three seconds by the shell's clock, without waiting.
three_seconds() {
  SECONDS=$((SECONDS + 3))
  echo "its output"
}

failing_step() {
  SECONDS=$((SECONDS + 2))
  return 4
}

# Succeeds when an end line shows the seconds the step added to the shell's
# clock plus the ones the machine really took, which are at most those that
# passed in the test since it began, and one more for the clock's whole
# seconds. A loaded machine overshoots an exact number, never this bound.
# Arguments:
#   The end line, the seconds the step added, the SECONDS the test began at.
seconds_are_the_steps() {
  local shown
  [[ "$1" =~ \(([0-9]+)\ s\) ]] || return 1
  shown="${BASH_REMATCH[1]}"
  ((shown >= $2 && shown <= $2 + SECONDS - $3 + 1))
}

# Covers: audit-fixes R7
@test "a timed step prints its start, its output, then ok with its seconds" {
  local began="${SECONDS}"
  run --separate-stderr step::timed 'a step' three_seconds

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "its output" ]]
  [[ "${stderr_lines[0]}" =~ ^${stamp}\ start:\ a\ step$ ]]
  [[ "${stderr_lines[1]}" =~ ^${stamp}\ ok:\ a\ step\ \([0-9]+\ s\)$ ]]
  seconds_are_the_steps "${stderr_lines[1]}" 3 "${began}"
}

# Covers: audit-fixes R7
@test "a failed timed step ends with its seconds and its status" {
  local began="${SECONDS}"
  run --separate-stderr step::timed 'a step' failing_step

  [[ "${status}" -eq 4 ]]
  [[ "${stderr_lines[1]}" =~ ^${stamp}\ ==\>\ a\ step\ failed\ \([0-9]+\ s\)$ ]]
  seconds_are_the_steps "${stderr_lines[1]}" 2 "${began}"
}

@test "a step's time lines are picked from its output and indented" {
  output="$(printf '%s\n' 'noise' '[2026-12-02 02:34:05] start: inner' \
    'more noise [2026-12-02 02:34:05] start: not at the start' \
    '  [2026-12-02 02:35:05] ok: inner (60 s)')"

  run step::lines "${output}"

  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == '  [2026-12-02 02:34:05] start: inner' ]]
  [[ "${lines[1]}" == '    [2026-12-02 02:35:05] ok: inner (60 s)' ]]
  [[ "${#lines[@]}" -eq 2 ]]
}

@test "output without time lines picks nothing and succeeds" {
  run step::lines 'noise'

  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
}

@test "the slowest steps print slowest first, ten at most, after the run's seconds" {
  local count
  for count in 1 2 3 4 5 6 7 8 9 10 11 12; do
    # shellcheck disable=SC2034,SC2030 # step::print_slowest reads it.
    step_seconds["step ${count}"]="${count}"
  done
  SECONDS=100

  run step::print_slowest

  # The shell's clock runs on: a loaded machine can cross a second between the
  # assignment and the print, but never more than the test's own seconds.
  local shown
  [[ "${lines[0]}" =~ ^took:\ ([0-9]+)\ s\ in\ all$ ]]
  shown="${BASH_REMATCH[1]}"
  ((shown >= 100 && shown <= SECONDS))
  [[ "${lines[1]}" == 'took: 12 s step 12' ]]
  [[ "${lines[2]}" == 'took: 11 s step 11' ]]
  [[ "${lines[10]}" == 'took: 3 s step 3' ]]
  [[ "${#lines[@]}" -eq 11 ]]
}

@test "a step run with its output kept prints its start, then its end and output, and gives its status" {
  run step::run 'a step' sh -c 'echo why; exit 3'

  [[ "${status}" -eq 3 ]]
  [[ "${lines[0]}" =~ ^${stamp}\ start:\ a\ step$ ]]
  [[ "${lines[1]}" =~ ^${stamp}\ ==\>\ a\ step\ failed\ \([0-9]+\ s\):$ ]]
  [[ "${lines[2]}" == why ]]
}

@test "a passing step run hides its output and keeps its seconds for the slowest steps" {
  step::run 'a step' echo hidden >"${BATS_TEST_TMPDIR}/out"

  [[ "$(<"${BATS_TEST_TMPDIR}/out")" != *hidden* ]]
  # shellcheck disable=SC2031 # This test's own steps.
  [[ "${step_seconds["a step"]}" =~ ^[0-9]+$ ]]
}

@test "a step run prints the time lines inside it as they happen, before its end" {
  out="${BATS_TEST_TMPDIR}/out"
  export out
  # The inner step passes only once its own time line is in the outer log.
  # shellcheck disable=SC2016 # The inner shell expands it.
  step::run outer bash -c '
    echo "[2026-12-02 10:00:00] start: inner"
    for _ in {1..50}; do
      grep -q "start: inner" "${out}" && exit 0
      sleep 0.1
    done
    exit 1' >"${out}"

  mapfile -t lines <"${out}"
  [[ "${lines[1]}" == '  [2026-12-02 10:00:00] start: inner' ]]
  [[ "${lines[2]}" =~ ^${stamp}\ ok:\ outer\ \([0-9]+\ s\)$ ]]
}

# Covers: step-log R12
@test "step::start_at prints a start line with the time it is given" {
  run step::start_at '2026-12-05 10:00:00' x

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == '[2026-12-05 10:00:00] start: x' ]]
}

# Covers: step-log R12
@test "step::start prints the host's time as before" {
  run step::start x

  [[ "${output}" =~ ^${stamp}\ start:\ x$ ]]
}

# Covers: step-log R12
@test "sourcing the file twice keeps step_seconds and fails nothing" {
  step_seconds['kept']=7

  # shellcheck source=/dev/null
  source scripts/step-times.sh

  [[ "${step_seconds[kept]}" == 7 ]]
}
