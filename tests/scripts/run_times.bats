# The POSIX sh scripts' start and end lines around their whole run, on
# stderr, in the format of the Bash scripts' step times (step-times.sh).

bats_require_minimum_version 1.5.0

setup() {
  # A line's date and time, as `date '+%F %T'` prints them.
  stamp='\[[0-9]{4}-[0-9]{2}-[0-9]{2} [0-9]{2}:[0-9]{2}:[0-9]{2}\]'
  script="${BATS_TEST_TMPDIR}/script.sh"
}

# Writes a POSIX script that runs the body given as its main, timed.
write_script() {
  printf '%s\n' 'set -eu' ". '${PWD}/scripts/run-times.sh'" \
    "main() {" "$1" "}" 'run_timed a-script main "$@"' >"${script}"
}

@test "a run prints its start, its output, then ok with its seconds, on stderr" {
  write_script '  echo its output'

  run --separate-stderr sh "${script}"

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == 'its output' ]]
  [[ "${stderr_lines[0]}" =~ ^${stamp}\ start:\ a-script$ ]]
  [[ "${stderr_lines[1]}" =~ ^${stamp}\ ok:\ a-script\ \([0-9]+\ s\)$ ]]
}

@test "a run that fails ends with failed and its status" {
  write_script '  exit 3'

  run --separate-stderr sh "${script}"

  [[ "${status}" -eq 3 ]]
  [[ "${stderr_lines[1]}" =~ ^${stamp}\ ==\>\ a-script\ failed\ \([0-9]+\ s\)$ ]]
}

@test "the run keeps its errexit: a failed command stops it" {
  write_script '  false
  echo not reached'

  run --separate-stderr sh "${script}"

  [[ "${status}" -eq 1 ]]
  [[ -z "${output}" ]]
}

# Writes a POSIX script that runs step_timed with the given arguments, then
# prints the status and whether errexit is still on.
write_step_script() {
  # shellcheck disable=SC2016 # The script's lines are in single quotes.
  printf '%s\n' 'set -eu' ". '${PWD}/scripts/run-times.sh'" \
    'status=0' "$1 || status=\$?" \
    'case $- in *e*) echo "errexit on" ;; *) echo "errexit off" ;; esac' \
    'echo "status ${status}"' >"${script}"
}

# Covers: step-log R11, R12
@test "step_timed prints start and ok lines on stderr only and returns the command's status" {
  write_step_script 'step_timed a-step true'

  run --separate-stderr sh "${script}"

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == $'errexit on\nstatus 0' ]]
  [[ "${#stderr_lines[@]}" -eq 2 ]]
  [[ "${stderr_lines[0]}" =~ ^${stamp}\ start:\ a-step$ ]]
  [[ "${stderr_lines[1]}" =~ ^${stamp}\ ok:\ a-step\ \([0-9]+\ s\)$ ]]
}

# Covers: step-log R11, R12
@test "step_timed on a failing command prints failed and returns its status" {
  write_step_script 'step_timed a-step sh -c "exit 5"'

  run --separate-stderr sh "${script}"

  [[ "${output}" == $'errexit on\nstatus 5' ]]
  [[ "${stderr_lines[1]}" =~ ^${stamp}\ ==\>\ a-step\ failed\ \([0-9]+\ s\)$ ]]
}

# Covers: step-log R12
@test "step_timed leaves errexit off when it was off" {
  printf '%s\n' ". '${PWD}/scripts/run-times.sh'" 'step_timed a-step true' \
    'case $- in *e*) echo "errexit on" ;; *) echo "errexit off" ;; esac' \
    >"${script}"

  run --separate-stderr sh "${script}"

  [[ "${output}" == 'errexit off' ]]
  [[ "${stderr_lines[0]}" =~ ^${stamp}\ start:\ a-step$ ]]
}
