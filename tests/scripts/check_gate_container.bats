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
  dev shellcheck a.sh
  [[ "$(cat "${calls}")" == 'plain -- shellcheck a.sh' ]]
}

@test "dev keeps the command's status, and a step is one call whatever the command" {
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

@test "the shell files are listed after the instance is open" {
  local opened listed
  opened="$(grep -n '^  instance::open run || exit$' scripts/check | cut -d: -f1)"
  listed="$(grep -n '  if shell_files_listed ' scripts/check | cut -d: -f1)"
  [[ -n "${opened}" && -n "${listed}" ]]
  ((listed > opened))
}
