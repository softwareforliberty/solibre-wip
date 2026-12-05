# Covers: gate-speed R2

# The gate's C checks: GCC's static analyzer on each file, several at once,
# and cppcheck, which keeps what it found in each file between runs outside
# a full one. They run the build image's tools in this container, from the
# repository, on files in a scratch folder.

setup() {
  export CPPCHECK_DIR="${BATS_TEST_TMPDIR}/cppcheck"
  # The gate sets its own options and exit trap, which would hide a failure.
  exit_trap="$(trap -p EXIT)"
  # shellcheck source=/dev/null
  source scripts/check
  # Back to bats' own options, which the gate's would replace.
  set +u +o pipefail
  set -e
  eval "${exit_trap}"
  # shellcheck disable=SC2329 # The gate's functions call this.
  dev() { "$@"; }
  files="${BATS_TEST_TMPDIR}/c"
  mkdir -p "${files}"
  for n in 1 2 3; do
    printf 'int Good%s(int x) { return x + %s; }\n' "${n}" "${n}" >"${files}/good${n}.c"
  done
  printf '#include <stdlib.h>\nvoid Leak(void) { char *p = malloc(4); if (p) { p[0] = 0; } }\n' \
    >"${files}/leak.c"
  printf 'int OutOfBounds(void) { int a[2] = {0, 1}; return a[3]; }\n' \
    >"${files}/bounds.c"
  # shellcheck disable=SC2034 # The gate's functions read it.
  GATE_MODE=commit
}

@test "every clean C file passes the analyzer" {
  run c_compile "${files}"/good*.c
  [[ "${status}" -eq 0 ]]
}

@test "a file the analyzer flags fails the compile, among clean ones, and is named" {
  run c_compile "${files}/good1.c" "${files}/leak.c" "${files}/good2.c" \
    "${files}/good3.c"
  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *leak.c* ]]
  [[ "${output}" == *analyzer-malloc-leak* ]]
}

@test "cppcheck keeps its findings in build/cppcheck outside a full run, and none in one" {
  # Without kcov's BASH_ENV, in the audit's coverage run, which the gate's
  # set -u would stop.
  # shellcheck disable=SC2016 # The inner shell expands these.
  run env -u CPPCHECK_DIR -u BASH_ENV bash -c 'source "$1" && echo "${CPPCHECK_DIR}"' \
    bash scripts/check
  [[ "${output}" == build/cppcheck ]]
  run cppcheck_build_dir c
  [[ "${output}" == "${CPPCHECK_DIR}/c" ]]
  # The folder is made by the step that runs cppcheck, never by the gate's
  # own shell (two-instances R26).
  [[ ! -e "${CPPCHECK_DIR}/c" ]]
  # shellcheck disable=SC2034 # The gate's functions read it.
  GATE_MODE=all
  run cppcheck_build_dir c
  [[ -z "${output}" ]]
}

@test "cppcheck finds a bug again when it ran before, with its folder" {
  run c_static_analysis "${files}"/good*.c "${files}/bounds.c"
  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *arrayIndexOutOfBounds* ]]
  [[ -n "$(ls "${CPPCHECK_DIR}/c")" ]]
  run c_static_analysis "${files}"/good*.c "${files}/bounds.c"
  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *arrayIndexOutOfBounds* ]]
}
