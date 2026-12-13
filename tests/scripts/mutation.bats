# Covers: mutation-scope R13, R14, R15, R16, R17, R18
#
# scripts/mutation runs the audit's C mutation check over every program. Its
# cases source the script, which runs nothing when sourced, and stand in for
# the checks and for the instance, which the audit's own tests cover.

# shellcheck disable=SC2030,SC2031

bats_require_minimum_version 1.5.0

setup() {
  work="$(mktemp -d)"
  export LOG="${work}/log"
  : >"${LOG}"
  mutation="${BATS_TEST_DIRNAME}/../../scripts/mutation"
  # Sourced after the script; each case exports the variables the stand-ins read.
  cat >"${work}/run.sh" <<'RUN'
source "$1"
log() { echo "$*" >>"${LOG}"; }
disk_floor() { log floor; }
instance::open() { log "open $*"; }
instance::run_weight() { log "weight $1"; }
start_priority::launch() { log "launch $*"; }
make() {
  log "make $*"
  [[ -z "${VENDOR_FAILS:-}" ]]
}
c_mutation_tests() {
  log "c_mutation_tests $*"
  echo "a result line" >>"${RESULTS}"
  echo "another result line" >>"${RESULTS}"
  [[ -z "${MUTATION_FAILS:-}" ]]
}
shift
"$@"
RUN
}

teardown() {
  rm -rf -- "${work}"
}

mutation_function() {
  run --separate-stderr bash "${work}/run.sh" "${mutation}" "$@"
}

# Covers: mutation-scope R14
@test "any argument prints the usage on stderr and exits 2, running nothing" {
  run --separate-stderr "${mutation}" now
  [[ "${status}" -eq 2 ]]
  [[ "${stderr}" == "usage: scripts/mutation" ]]
  [[ -z "${output}" ]]
}

# Covers: mutation-scope R14
@test "an argument given to a front is refused before the priority launch" {
  mutation_function main now
  [[ "${status}" -eq 2 ]]
  [[ "${stderr}" == "usage: scripts/mutation" ]]
  [[ ! -s "${LOG}" ]]
}

# Covers: mutation-scope R16
@test "the front launches the body at the audit's niceness and weight" {
  mutation_function main
  [[ "$(<"${LOG}")" == "launch 10 -- env SOLIBRE_RUN_WEIGHT=10 "*" ${work}/run.sh --start-priority-body" ]]
}

# Covers: mutation-scope R13, R15, R16, R17, R18
@test "the body opens an audit run, runs vendor then the C mutation check over every program, and prints as the audit" {
  mutation_function main --start-priority-body "${work}/folder"

  [[ "${status}" -eq 0 ]]
  [[ "$(<"${LOG}")" == "floor
open run --audit
make vendor
c_mutation_tests every_program" ]]
  [[ "${output}" == *"ok: vendor ("* ]]
  [[ "${output}" == *"ok: c mutation tests ("* ]]
  [[ "${output}" == *$'\n  a result line\n  another result line\n'* ]]
  [[ "${output}" == *$'\ntook: '*" s in all"* ]]
  [[ "${output}" == *"took: "*" s c mutation tests"* ]]
}

# Covers: mutation-scope R15
@test "a failed check prints its name on stderr and exits 1" {
  export MUTATION_FAILS=1
  mutation_function main --start-priority-body "${work}/folder"

  [[ "${status}" -eq 1 ]]
  [[ "${stderr}" == *"Failed: c mutation tests" ]]
}

# Covers: mutation-scope R17
@test "a failed vendor check exits 1 and the C mutation check still reports" {
  export VENDOR_FAILS=1
  mutation_function main --start-priority-body "${work}/folder"

  [[ "${status}" -eq 1 ]]
  [[ "${stderr}" == *"Failed: vendor" ]]
}

# Covers: mutation-scope R13
@test "the whole-tree check is the audit's, with the selector that keeps every program" {
  run grep -c 'c_mutation_tests every_program' "${mutation}"
  [[ "${output}" -eq 1 ]]
  run grep -c 'mutation-steps' "${mutation}"
  [[ "${output}" -eq 0 ]]
}
