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
