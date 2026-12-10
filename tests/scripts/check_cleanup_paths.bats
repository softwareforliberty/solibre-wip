# Covers: shared-store R1, R4, R5, R6
# shellcheck disable=SC2016 # The patterns name the scripts' own variables.
#
# What the gate and test-one make for themselves, as a script that sources
# them leaves it: each ends with the status it had, or 130, 143 and 129 after
# INT, TERM and HUP, and nothing of the run's scratch is left, nor anything in
# TMPDIR, which the step times' files used to fill.

setup() {
  work="$(mktemp -d)"
  mkdir "${work}/tmp"
  repo="${PWD}"
}

teardown() {
  rm -rf "${work}"
}

# Runs a script that sources the given file, runs a check and a background
# check, and ends as the second argument says. It notes the run's scratch
# folder, and the contents of TMPDIR while the checks ran.
run_sourcing() {
  cat >"${work}/script.bash" <<SCRIPT
set -euo pipefail
cd "${repo}"
source "$1"
RUN_OPENED=1
printf '%s' "\${CLEANUP_DIR}" >"${work}/dir"
check 'a check' true
background 'a background check' true
finish_background
ls -A "${work}/tmp" >"${work}/tmp-listing"
$2
SCRIPT
  TMPDIR="${work}/tmp" run bash "${work}/script.bash"
}

@test "the gate and test-one end with the status they had, and leave nothing" {
  local file ending
  for file in scripts/check scripts/test-one; do
    for ending in 0 3; do
      run_sourcing "${file}" "exit ${ending}"
      [[ "${status}" -eq "${ending}" ]]
      [[ -n "$(cat "${work}/dir")" ]]
      [[ ! -e "$(cat "${work}/dir")" ]]
      [[ -z "$(ls -A "${work}/tmp")" ]]
    done
  done
}

@test "the gate and test-one end with 130 after INT, 143 after TERM and 129 after HUP, and leave nothing" {
  local file signal
  for file in scripts/check scripts/test-one; do
    for signal in INT:130 TERM:143 HUP:129; do
      run_sourcing "${file}" "kill -${signal%:*} \$\$; sleep 5"
      [[ "${status}" -eq "${signal#*:}" ]]
      [[ ! -e "$(cat "${work}/dir")" ]]
      [[ -z "$(ls -A "${work}/tmp")" ]]
    done
  done
}

@test "the step times' files are made under the run's scratch folder, not in TMPDIR" {
  run_sourcing scripts/check 'exit 0'
  [[ "${status}" -eq 0 ]]
  [[ "$(cat "${work}/tmp-listing")" == "$(basename "$(cat "${work}/dir")")" ]]
}

@test "the gate and test-one run the floor, which names no image, before they open the instance" {
  local floor open
  run grep -c 'sh "${SCRIPTS_DIR}/disk-floor.sh"$' scripts/check
  [[ "${output}" -eq 1 ]]
  floor="$(grep -n '^  disk_floor || exit$' scripts/check | head -n 1 | cut -d: -f1)"
  open="$(grep -n '^  instance::open run || exit$' scripts/check | head -n 1 | cut -d: -f1)"
  [[ -n "${floor}" && -n "${open}" && "${floor}" -lt "${open}" ]]
  floor="$(grep -n '^  disk_floor || exit$' scripts/test-one | head -n 1 | cut -d: -f1)"
  open="$(grep -n '^  instance::open command || exit$' scripts/test-one | head -n 1 | cut -d: -f1)"
  [[ -n "${floor}" && -n "${open}" && "${floor}" -lt "${open}" ]]
}

# Covers: two-instances R5, R19
@test "a command of the gate runs in a step, whose scratch folder is its own and goes with it" {
  run grep -c '/os/scripts/cleanup.sh' scripts/check
  [[ "${output}" -eq 0 ]]
  run grep -c 'TMPDIR="${CLEANUP_DIR}"' scripts/check
  [[ "${output}" -eq 0 ]]
  grep -q '^  instance::step plain -- "\$@"$' scripts/check
}
