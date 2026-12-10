# Covers: gate-speed R8; two-instances R5, R19, R43

# What replaced the gate container: the gate's quick checks run as plain steps
# of the checkout's instance (R43 replacing gate-speed R8's container), each
# with a /tmp and a root of its own, which go with the step, so nothing one
# command leaves behind reaches the next. A stand-in for Instance's step
# records its calls.

setup() {
  # The gate sets its own options and exit trap, which would hide a failure.
  exit_trap="$(trap -p EXIT)"
  # shellcheck source=/dev/null
  source scripts/check
  # Back to bats' own options, which the gate's would replace.
  set +u +o pipefail
  set -e
  eval "${exit_trap}"
  calls="${BATS_TEST_TMPDIR}/calls"
  # shellcheck disable=SC2329 # The gate's functions call this.
  instance::step() {
    printf '%s\n' "$*" >>"${calls}"
    return "${STEP_STATUS:-0}"
  }
}

@test "dev runs its command as one plain step" {
  # shellcheck disable=SC2034 # The gate's dev reads it.
  RUN_OPENED=1
  dev shellcheck a.sh
  [[ "$(cat "${calls}")" == 'plain -- shellcheck a.sh' ]]
}

@test "dev keeps the command's status, and a step is one call whatever the command" {
  # shellcheck disable=SC2034 # The gate's dev reads it.
  RUN_OPENED=1
  STEP_STATUS=3 run dev sh -c 'exit 3'
  [[ "${status}" -eq 3 ]]
  [[ "$(wc -l <"${calls}")" -eq 1 ]]
}

@test "the gate has no container of its own to start, replace or ask for" {
  run declare -F gate_container gate_container_state make_tree_volume \
    tree_volume run_name vendor_mounts vendor_ready fill_vendor vendor_dirs
  [[ "${status}" -ne 0 ]]
  [[ -z "${GATE_READY+set}" && -z "${GATE_CONTAINER+set}" ]]
}

@test "the gate runs no docker command: Instance and the image builder do" {
  run grep -nE '^[^#]*(^|[^[:alnum:]_./-])docker[[:space:]]+(run|exec|build|volume|container|image|inspect|rm)' \
    scripts/check
  [[ "${status}" -eq 1 ]]
}

# The shell file list comes from shfmt in a step, which needs the instance's
# image: it is taken after the instance is open, and a failure to take it is
# reported, never read as an empty list.

@test "a failing shfmt -f stops the shell file list with its message" {
  # shellcheck disable=SC2329 # The function under test calls this.
  dev() {
    echo 'no such image' >&2
    return 1
  }
  local shell_files=()
  run shell_files_listed a.sh
  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *'no such image'* ]]
  [[ "${output}" == *'could not list the shell files'* ]]
}

@test "a good shfmt -f fills the shell file list, with the Bash profile" {
  # shellcheck disable=SC2329 # The function under test calls this.
  dev() { printf '%s\n' a.sh b.bats; }
  local shell_files=()
  shell_files_listed a.sh
  [[ "${shell_files[*]}" == 'a.sh b.bats src/org.gnu.bash/profile' ]]
}

@test "the shell file list holds only what the step prints on stdout" {
  # shellcheck disable=SC2329 # The function under test calls this.
  dev() {
    printf '%s\n' 'step: shfmt -f is taking long' >&2
    printf '%s\n' a.sh
  }
  local shell_files=()
  shell_files_listed a.sh 2>/dev/null
  [[ "${shell_files[*]}" == 'a.sh src/org.gnu.bash/profile' ]]
}

# Drives main with fakes that record every call, checking one name only, so
# the checks themselves stay out of it. The fake step fails `shfmt -f` when
# SHFMT_F_STATUS says so.
run_main_recording() {
  # shellcheck disable=SC2329 # main calls these.
  disk_floor() { :; }
  # shellcheck disable=SC2329
  take_checkout_times() { :; }
  # shellcheck disable=SC2329
  instance::open() { echo "open $*" >>"${calls}"; }
  # shellcheck disable=SC2329
  instance::step() {
    echo "step $*" >>"${calls}"
    [[ "$*" != *'shfmt -f'* ]] || {
      echo 'no such image' >&2
      return "${SHFMT_F_STATUS:-0}"
    }
  }
  run main --only "${ONLY_CHECK:-shell lint}"
}

# Covers: gate-speed R8
@test "a run whose shell files cannot be listed fails and checks none of them" {
  SHFMT_F_STATUS=1 run_main_recording
  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *'could not list the shell files'* ]]
  [[ "${output}" == *'Failed: shell files'* ]]
}

# Covers: gate-speed R8
@test "a failed listing records no shfmt -d step" {
  # shfmt -d with no files would read standard input and pass. Only the
  # named check runs, so a shfmt -d step shows the guard no longer skips it.
  SHFMT_F_STATUS=1 ONLY_CHECK='shell format' run_main_recording
  [[ "${output}" == *'could not list the shell files'* ]]
  run ! grep -q 'shfmt -d' "${calls}"
}

@test "the shell files are listed after the instance is open" {
  run_main_recording
  [[ "${status}" -eq 0 ]]
  [[ "$(grep -nE '^open run$|shfmt -f' "${calls}" | cut -d: -f2- | cut -c1-8)" == 'open run
step pla' ]]
}
