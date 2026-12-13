# Covers: test-scaffolding R14, R15, R16, R17, R18, R20, R28, R32;
# gate-speed R13, R14, R15; two-instances R5, R20, R21, R22, R26, R27, R28,
# R29, R38
#
# The audit's functions run against a fake of Instance's library and a fake
# `git`. The fake library logs each call (`open`, `step`, `empty`, `publish`),
# and its `step` answers from the variables a case sets: LISTING and
# LIST_FAILS for the program listing, CHECK_FAILS and CHECK_OUT for the list
# check, FAILING_PROGRAM for one program's step. The fake git lists the bats
# files in BATS_FILES, one a line, or a.bats.

# Each case exports its variables for the fakes the audit function runs.
# shellcheck disable=SC2030,SC2031
setup() {
  work="$(mktemp -d)"
  mkdir -p "${work}/bin" "${work}/repo/scripts"
  cp "${BATS_TEST_DIRNAME}/../../scripts/gate-folder.sh" "${work}/repo/scripts/"
  cat >"${work}/fake.bash" <<'FAKE'
# A stand-in for Instance's library, sourced after the audit.
log() {
  until mkdir "${LOG}.lock" 2>/dev/null; do :; done
  echo "$*" >>"${LOG}"
  rmdir "${LOG}.lock"
}
disk_floor() { log "floor"; }
instance::open() { log "open $*"; }
instance::empty() {
  log "empty $1"
  [[ -z "${EMPTY_FAILS:-}" ]]
}
instance::publish_rootfs() {
  log "publish $*"
  [[ -z "${PUBLISH_FAILS:-}" ]]
}
INSTANCE_H=abcdef012345
# The timed checks run through the front (gate-speed-3 R32): the stand-in runs
# the command's step as the instance's stand-in, without the front.
instance::run_weight() { log "weight $1"; }
instance::image_id() { echo image0; }
# Runs plan_builds for the programs given, whose sources are src/<name>.c, and
# prints what it planned, a program and its key a line, sorted.
plan_case() {
  local -A planned=()
  local programs=("$@") sources=() image=image0 program
  for program in "${programs[@]}"; do sources+=("src/${program##*/}.c"); done
  plan_builds
  for program in "${!planned[@]}"; do echo "${program} ${planned[${program}]}"; done | sort
}
start_priority::run() {
  shift 2
  instance::step "$@"
}
instance::step() {
  local words
  words="$(printf '%s ' "$@" | tr '\n' ' ')"
  log "step ${words}"
  case "${words}" in
    store*records*)
      # The full-run pass's lookup (gate-speed-3 R19): found when the tree
      # given is PASS_TREE, and a failed step when PASS_STEP_FAILS is set.
      [ -z "${PASS_STEP_FAILS:-}" ] || return 1
      [[ "${words}" == *" sh ${PASS_TREE:-none} " ]] ;;
    obj*tools.mutationscope*)
      # The scope step: the branch changes come on stdin, and SCOPE_OUT is the
      # programs it prints.
      cat >"${LOG}.stdin"
      [ -z "${SCOPE_FAILS:-}" ] || { echo "scope tool failed"; return 1; }
      printf '%s' "${SCOPE_OUT:-}" ;;
    *_print-test-programs*)
      [ -z "${LIST_FAILS:-}" ] || return 1
      printf '%s\n' "${LISTING:-}" ;;
    *check-list*)
      [ -z "${CHECK_FAILS:-}" ] || return 1
      printf '%s' "${CHECK_OUT:-}" ;;
    mutation*_print-test-builds*)
      # The plan of the builds: PLAN_OUT's lines, `<program> <key>` or
      # `<program> -`, and a failed step when PLAN_FAILS is set.
      [ -z "${PLAN_FAILS:-}" ] || return 1
      printf '%s' "${PLAN_OUT:-}" ;;
    mutation*)
      # Records when each program's run starts and ends.
      program="$(sed 's/.* sh \([^ ]*\) .*/\1/' <<<"${words}")"
      echo "start ${program}" >>"${MULL_RUNS:-/dev/null}"
      echo "end ${program}" >>"${MULL_RUNS:-/dev/null}"
      # The first line, built or reused, comes before the step can fail
      # (mutation-build-reuse R12, R13).
      case "${words}" in *" - ") echo built ;; *) echo reused ;; esac
      case "${words}" in *" ${FAILING_PROGRAM:-no-program} "*) return 1 ;; esac
      # UNKNOWN lists "<program> <reason>" a line: the program's recorder could
      # not learn its inputs, and its step says so after its key, as the real
      # step does (audit-unknown-inputs R1).
      unknown="$(grep "^${program} " <<<"${UNKNOWN:-}" | cut -d' ' -f2- || true)"
      if [[ -n "${unknown}" ]]; then
        printf 'key -\nunknown %s\n' "${unknown}"
        case "${words}" in *" ${FAILING_AFTER:-no-program} "*) return 1 ;; esac
        return 0
      fi
      case "${words}" in
        *" ${UNCHANGED_PROGRAM:-no-program} "*)
          printf 'unchanged\n%s: 100.0%% of 3 mutants\nsrc/x.c:1:1: m\n' \
            "${UNCHANGED_PROGRAM}" ;;
        *) echo "key the-key" ;;
      esac ;;
    *"mull_score.py score"*)
      case "${words}" in *" ${SCORER_FAILS:-no-program} "*) return 1 ;; esac
      printf 'result for %s\n' "$(sed 's/.* sh \([^ ]*\) .*/\1/' <<<"${words}")" ;;
    *"mutmut run"*) [ -z "${MUTMUT_FAILS:-}" ] || return 1 ;;
    *"kcov --merge"*) [ -z "${MERGE_FAILS:-}" ] || return 1 ;;
    *coverage_summary*) echo "shell coverage: 90.0% of 10 lines" ;;
    helper*) [ -z "${HELPER_FAILS:-}" ] || return 1 ;;
    device*) [ -z "${DEVICE_FAILS:-}" ] || return 1 ;;
    display*) [ -z "${DISPLAY_FAILS:-}" ] || return 1 ;;
    make*-s\ _udev-imports*) [ -z "${UDEV_IMPORTS_FAIL:-}" ] || return 1 ;;
    make*_lint-gui-check*) [ -z "${CXX_EDGES_FAIL:-}" ] || return 1 ;;
    make*tools.fuzzcheck*)
      printf '%s' "${FUZZ_OUT:-}"
      [ -z "${FUZZ_FAILS:-}" ] || return 1 ;;
    make*_text-area-speed*)
      printf '%s' "${SPEED_OUT:-}"
      [ -z "${SPEED_FAILS:-}" ] || return 1 ;;
    make*-imports*) [ -z "${HELPER_IMPORTS_FAIL:-}" ] || return 1 ;;
    make*_c-test-programs*) [ -z "${MAKE_PROGRAMS_FAIL:-}" ] || return 1 ;;
    vendor*) [ -z "${PRISTINE_FAILS:-}" ] || return 1 ;;
  esac
}
FAKE
  # What the parallel coverage jobs run their steps through: it logs the call
  # and fails a shard whose bats file KCOV_FAILS names, or any when it is 1.
  cat >"${work}/instance-cli" <<'CLI'
#!/bin/sh
until mkdir "${LOG}.lock" 2>/dev/null; do :; done
echo "cli $*" >>"${LOG}"
rmdir "${LOG}.lock"
[ -z "${KCOV_FAILS:-}" ] || exit 1
CLI
  cat >"${work}/bin/git" <<'GIT'
#!/bin/sh
case "$*" in
  'rev-parse HEAD^{tree}') printf '%s\n' "${HEAD_TREE:-the-tree}" ;;
  'status --porcelain') printf '%s' "${PORCELAIN:-}" ;;
  'rev-parse --short=12 HEAD') printf '%s\n' "${HEAD_COMMIT:-0123456789ab}" ;;
  'rev-parse --verify --quiet refs/heads/master') [ -z "${NO_MASTER:-}" ] ;;
  'merge-base HEAD master')
    [ -z "${NO_COMMON:-}" ] || exit 1
    [ -z "${GIT_FAILS:-}" ] || { echo 'fatal: bad object HEAD' >&2; exit 128; }
    printf '%s\n' "${BASE:-base0}" ;;
  'diff --name-status -z --no-renames '*) printf '%b' "${CHANGES:-}" ;;
  'ls-files -z --others --exclude-standard') printf '%b' "${UNTRACKED:-}" ;;
  show*) exit 1 ;;
  *) printf '%s\n' "${BATS_FILES:-tests/scripts/a.bats}" ;;
esac
GIT
  cat >"${work}/bin/make" <<'MAKE'
#!/bin/sh
echo "make $*" >>"${LOG}"
MAKE
  chmod +x "${work}/bin/git" "${work}/bin/make" "${work}/instance-cli"
  export LOG="${work}/log"
  export CALLS="${work}/calls"
  export INSTANCE_CLI="${work}/instance-cli"
  : >"${LOG}"
  results="${work}/results"
  : >"${results}"
  audit="${BATS_TEST_DIRNAME}/../../scripts/audit"
}

teardown() {
  rm -rf -- "${work}" /os/build/obj/tests/mull
}

# Runs an audit function in a scratch repository with the fakes first on PATH.
# The wrapper is a script file, not `bash -c`: kcov's helper reads BASH_SOURCE
# at the top level of a `-c` shell, where `set -u` makes it fail.
audit_function() {
  write_runner
  run bash "${work}/run.sh" "${work}/repo" "${work}" "${results}" "${audit}" "$@"
}

# Runs an audit function that prints NUL-separated fields, as audit_function
# does, with each NUL shown as `|`.
audit_fields() {
  write_runner
  run bash -c 'bash "$@" | tr "\0" "|"' _ "${work}/run.sh" "${work}/repo" \
    "${work}" "${results}" "${audit}" "$@"
}

write_runner() {
  cat >"${work}/run.sh" <<'RUN'
cd "$1" && PATH="$2/bin:$PATH" && source "$4" && source "$2/fake.bash" \
  && RESULTS="$3" \
  && image_builder() { echo "build-image $*" >>"${LOG}"; } \
  && CLEANUP_DIR="$2/cleanup" && mkdir -p "${CLEANUP_DIR}" && "${@:5}"
RUN
}

# Prints each step the case logged that matches a pattern, one a line.
steps() {
  grep -E "^step $1" "${LOG}" || true
}

# Prints the mutation steps of the programs, one a line, without the plan's.
program_steps() {
  steps mutation | grep -v '_print-test-builds' || true
}

# Covers: gate-speed R13, two-instances R29
@test "each bats file runs under kcov in a coverage step of its own, whole, with TEST_SHELL=bash and only scripts/ counted" {
  export BATS_FILES=$'tests/scripts/a.bats\ntests/scripts/b.bats'
  audit_function shell_coverage
  [[ "${status}" -eq 0 ]]
  run grep -c '^cli step coverage ' "${LOG}"
  [[ "${output}" -eq 2 ]]
  run grep '^cli step coverage .*a.bats' "${LOG}"
  [[ "${output}" == "cli step coverage --env PYTHONDONTWRITEBYTECODE=1 --env BATS_SHARD=1/1 -- env TEST_SHELL=bash kcov --include-path=/os/scripts /os/build/coverage/shell-parts/a-1 bats tests/scripts/a.bats" ]]
  run grep '^cli step coverage .*b.bats' "${LOG}"
  [[ "${output}" == *"--env BATS_SHARD=1/1 "*"/os/build/coverage/shell-parts/b-1 bats tests/scripts/b.bats" ]]
}

# Covers: two-instances R29
@test "the coverage steps run at most six at once" {
  run grep -n 'readonly COVERAGE_JOBS=6' "${audit}"
  [[ "${status}" -eq 0 ]]
  # shellcheck disable=SC2016 # The script's own text.
  run grep -c 'xargs -0 -n3 -P "${COVERAGE_JOBS}"' "${audit}"
  [[ "${output}" -eq 1 ]]
}

# Covers: gate-speed R13, two-instances R49
@test "the coverage jobs start with the slow files, in the order given, the smoke test in six shards" {
  audit_fields coverage_jobs tests/scripts/a.bats \
    tests/scripts/make_noop_build.bats tests/scripts/smoke_test.bats
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == $(printf '%s|' \
    1/1 /os/build/coverage/shell-parts/make_noop_build-1 \
    tests/scripts/make_noop_build.bats \
    1/6 /os/build/coverage/shell-parts/smoke_test-1 tests/scripts/smoke_test.bats \
    2/6 /os/build/coverage/shell-parts/smoke_test-2 tests/scripts/smoke_test.bats \
    3/6 /os/build/coverage/shell-parts/smoke_test-3 tests/scripts/smoke_test.bats \
    4/6 /os/build/coverage/shell-parts/smoke_test-4 tests/scripts/smoke_test.bats \
    5/6 /os/build/coverage/shell-parts/smoke_test-5 tests/scripts/smoke_test.bats \
    6/6 /os/build/coverage/shell-parts/smoke_test-6 tests/scripts/smoke_test.bats \
    1/1 /os/build/coverage/shell-parts/a-1 tests/scripts/a.bats) ]]
}

# Covers: gate-speed R13, two-instances R29
@test "the parts are merged into the report, in a coverage step, before the summary" {
  export BATS_FILES=$'tests/scripts/a.bats\ntests/scripts/smoke_test.bats'
  audit_function shell_coverage
  [[ "${status}" -eq 0 ]]
  run grep -n -e 'kcov --merge' -e 'coverage_summary' "${LOG}"
  [[ "${lines[0]}" == *"step coverage -- kcov --merge build/coverage/shell /os/build/coverage/shell-parts/smoke_test-1 /os/build/coverage/shell-parts/smoke_test-2 /os/build/coverage/shell-parts/smoke_test-3 /os/build/coverage/shell-parts/smoke_test-4 /os/build/coverage/shell-parts/smoke_test-5 /os/build/coverage/shell-parts/smoke_test-6 /os/build/coverage/shell-parts/a-1 " ]]
  [[ "${lines[1]}" == *"step read-only -- /opt/solibre-python/bin/python /os/scripts/coverage_summary.py build/coverage/shell "* ]]
}

# Covers: two-instances R26, R29
@test "the coverage folder is emptied before the shards and after the merge" {
  audit_function shell_coverage
  [[ "${status}" -eq 0 ]]
  run grep -n -e '^empty coverage' -e 'kcov --merge' -e '^cli step coverage' "${LOG}"
  [[ "${lines[0]}" == *"empty coverage" ]]
  [[ "${lines[1]}" == *"cli step coverage"* ]]
  [[ "${lines[2]}" == *"kcov --merge"* ]]
  [[ "${lines[3]}" == *"empty coverage" ]]
}

# Covers: gate-speed R14
@test "the audit runs the gate in full" {
  run grep -E "^ +check 'gate'" "${audit}"
  [[ "${output}" == "    check 'gate' scripts/check --all" ]]
}

@test "the gate step runs the gate when check-all passed nothing" {
  unset VIBES_CHECK_ALL_PASSED
  audit_function already_passed
  [[ "${status}" -ne 0 ]]
}

@test "the gate step runs the gate when check-all passed another tree" {
  export VIBES_CHECK_ALL_PASSED=another-tree
  audit_function already_passed
  [[ "${status}" -ne 0 ]]
}

@test "the gate step runs the gate when a file changed since check-all passed" {
  export VIBES_CHECK_ALL_PASSED=the-tree PORCELAIN=' M scripts/audit'
  audit_function already_passed
  [[ "${status}" -ne 0 ]]
}

# Runs the gate step and checks it only says the gate already passed.
gate_step_is_skipped() {
  audit_function gate_step

  [[ "${status}" -eq 0 ]]
  [[ "${output}" =~ ^${STAMP}\ ok:\ gate\ \(already\ passed\ on\ this\ tree\)$ ]]
}

@test "the gate step is skipped when check-all passed this tree and nothing changed" {
  export VIBES_CHECK_ALL_PASSED=the-tree
  gate_step_is_skipped
}

# Covers: gate-speed-3 R19
@test "the gate step is skipped when the store holds a full-run pass for this tree" {
  unset VIBES_CHECK_ALL_PASSED
  export PASS_TREE=the-tree
  gate_step_is_skipped
}

# Covers: gate-speed-3 R19
@test "a pass for another tree is not taken" {
  unset VIBES_CHECK_ALL_PASSED
  export PASS_TREE=another-tree
  audit_function already_passed
  [[ "${status}" -ne 0 ]]
}

# Covers: gate-speed-3 R19
@test "a pass is not taken for a checkout that is not clean" {
  unset VIBES_CHECK_ALL_PASSED
  export PASS_TREE=the-tree PORCELAIN=' M scripts/audit'
  audit_function already_passed
  [[ "${status}" -ne 0 ]]
}

# Covers: gate-speed-3 R19
@test "an empty tree is never passed, whatever VIBES_CHECK_ALL_PASSED says" {
  export VIBES_CHECK_ALL_PASSED='' PASS_TREE='' HEAD_TREE=''
  audit_function already_passed
  [[ "${status}" -ne 0 ]]
}

# Covers: gate-speed-3 R20
@test "a failed lookup runs the gate" {
  unset VIBES_CHECK_ALL_PASSED
  export PASS_TREE=the-tree PASS_STEP_FAILS=1
  audit_function already_passed
  [[ "${status}" -ne 0 ]]
}

# Covers: gate-speed-3 R19
@test "the pass is looked up in one store step, and not when check-all passed the tree" {
  unset VIBES_CHECK_ALL_PASSED
  export PASS_TREE=the-tree
  audit_function already_passed
  [[ "$(steps store | wc -l)" -eq 1 ]]
  : >"${LOG}"
  export VIBES_CHECK_ALL_PASSED=the-tree
  audit_function already_passed
  [[ "${status}" -eq 0 ]]
  [[ -z "$(steps store)" ]]
}

@test "the coverage summary line is appended to the results" {
  audit_function shell_coverage
  [[ "$(<"${results}")" == "shell coverage: 90.0% of 10 lines" ]]
}

@test "the coverage run replaces the old report" {
  mkdir -p "${work}/repo/build/coverage/shell"
  touch "${work}/repo/build/coverage/shell/old"
  audit_function shell_coverage
  [[ "${status}" -eq 0 ]]
  [[ ! -e "${work}/repo/build/coverage/shell/old" ]]
}

@test "the coverage run makes the report's parent folder" {
  audit_function shell_coverage
  [[ "${status}" -eq 0 ]]
  [[ -d "${work}/repo/build/coverage" ]]
}

@test "a failed coverage run fails without a summary" {
  export KCOV_FAILS=1
  audit_function shell_coverage
  [[ "${status}" -eq 1 ]]
  [[ ! -s "${results}" ]]
}

@test "a failed merge fails without a summary" {
  export MERGE_FAILS=1
  audit_function shell_coverage
  [[ "${status}" -eq 1 ]]
  [[ ! -s "${results}" ]]
}

@test "a failed listing fails and mutates nothing" {
  export LIST_FAILS=1
  audit_function c_mutation_tests every_program
  [[ "${status}" -eq 1 ]]
  run grep -c '^step mutation' "${LOG}"
  [[ "${output}" -eq 0 ]]
}

@test "a list with no source to mutate fails and says so" {
  export LISTING=$'core/test_a -\ncore/test_b -'
  audit_function c_mutation_tests every_program
  [[ "${status}" -eq 1 ]]
  [[ "${output}" == "no C test program has a source to mutate" ]]
  run grep -c '^step mutation' "${LOG}"
  [[ "${output}" -eq 0 ]]
}

@test "a malformed equivalent-mutant list fails before any program runs" {
  export LISTING='core/test_a src/a.c' CHECK_FAILS=1
  audit_function c_mutation_tests every_program
  [[ "${status}" -eq 1 ]]
  run grep -c '^step mutation' "${LOG}"
  [[ "${output}" -eq 0 ]]
  [[ ! -s "${results}" ]]
}

@test "a failing program fails the check and the others still run" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b src/b.c'
  export FAILING_PROGRAM=core/test_a
  audit_function c_mutation_tests every_program
  [[ "${status}" -eq 1 ]]
  [[ "$(<"${results}")" == "result for core/test_b
built 2 of 2 programs, the rest unchanged since they were built
inputs unknown for 0 of 2 programs
reused 0 of 2 programs, unchanged since they passed" ]]
}

# Covers: two-instances R27
@test "the programs are mutated one at a time, in order, each after an empty mutants folder" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b src/b.c\ncore/test_c src/c.c'

  audit_function c_mutation_tests every_program

  [[ "${status}" -eq 0 ]]
  [[ "$(<"${results}")" == "result for core/test_a
result for core/test_b
result for core/test_c
built 3 of 3 programs, the rest unchanged since they were built
inputs unknown for 0 of 3 programs
reused 0 of 3 programs, unchanged since they passed" ]]
  run grep -E -e '^empty mutants' -e '^step (mutation|scorer)' "${LOG}"
  [[ "${#lines[@]}" -eq 10 ]]
  [[ "${lines[0]}" == "step mutation -- "*_print-test-builds* ]]
  lines=("${lines[@]:1}")
  for ((i = 0; i < 9; i += 3)); do
    [[ "${lines[i]}" == "empty mutants" ]]
    [[ "${lines[i + 1]}" == "step mutation -- "* ]]
    [[ "${lines[i + 2]}" == "step scorer -- "* ]]
  done
}

# Covers: two-instances R27
@test "no Mull job count is read, and Mull's workers are the step's processors, four at most" {
  run grep -c 'MULL_JOBS' "${audit}"
  [[ "${output}" -eq 0 ]]
  # shellcheck disable=SC1090
  source "${audit}"
  # shellcheck disable=SC2016 # The script's own text.
  [[ "${MULL_PROGRAM}" == *'workers="$(nproc)"'* ]]
  # shellcheck disable=SC2016 # The script's own text.
  [[ "${MULL_PROGRAM}" == *'[ "${workers}" -le 4 ] || workers=4'* ]]
  # shellcheck disable=SC2016 # The script's own text.
  [[ "${MULL_PROGRAM}" == *'--workers "${workers}"'* ]]
}

@test "a program that fails among others still fails the step, and the rest are scored" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b src/b.c\ncore/test_c src/c.c'
  export FAILING_PROGRAM=core/test_b

  audit_function c_mutation_tests every_program

  [[ "${status}" -eq 1 ]]
  [[ "$(<"${results}")" == "result for core/test_a
result for core/test_c
built 3 of 3 programs, the rest unchanged since they were built
inputs unknown for 0 of 3 programs
reused 0 of 3 programs, unchanged since they passed" ]]
}

@test "every program's lines come first, then the unused exclusions" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b src/b.c'
  export CHECK_OUT='unused exclusion: src/z.c:1:1: m'
  audit_function c_mutation_tests every_program
  [[ "${status}" -eq 0 ]]
  [[ "$(<"${results}")" == "result for core/test_a
result for core/test_b
unused exclusion: src/z.c:1:1: m
built 2 of 2 programs, the rest unchanged since they were built
inputs unknown for 0 of 2 programs
reused 0 of 2 programs, unchanged since they passed" ]]
}

@test "a program without a source is not mutated" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b -'
  audit_function c_mutation_tests every_program
  [[ "${status}" -eq 0 ]]
  [[ "$(<"${results}")" == "result for core/test_a
built 1 of 1 programs, the rest unchanged since they were built
inputs unknown for 0 of 1 programs
reused 0 of 1 programs, unchanged since they passed" ]]
}

# Covers: gate-speed R12
@test "a program unchanged since it passed keeps its result lines and isn't scored" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b src/b.c'
  export UNCHANGED_PROGRAM=core/test_a
  audit_function c_mutation_tests every_program
  [[ "${status}" -eq 0 ]]
  [[ "$(<"${results}")" == "core/test_a: 100.0% of 3 mutants
src/x.c:1:1: m
result for core/test_b
built 2 of 2 programs, the rest unchanged since they were built
inputs unknown for 0 of 2 programs
reused 1 of 2 programs, unchanged since they passed" ]]
  [[ "${output}" == *"not mutating core/test_a: unchanged since it passed"* ]]
  [[ "${output}" == *"mutating core/test_b"* ]]
  run grep -c 'mull_score.py score' "${LOG}"
  [[ "${output}" -eq 1 ]]
}

# Covers: gate-speed-3 R35
@test "the check's last result line counts the programs reused, 0 included" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b src/b.c\ncore/test_c -'
  export UNCHANGED_PROGRAM=core/test_b
  audit_function c_mutation_tests every_program
  [[ "${status}" -eq 0 ]]
  [[ "$(tail -n 1 "${results}")" == "reused 1 of 2 programs, unchanged since they passed" ]]
}

# Covers: gate-speed-3 R35
@test "the reuse count is printed after the equivalent-mutant lines and when a program fails" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b src/b.c'
  export UNCHANGED_PROGRAM=core/test_b FAILING_PROGRAM=core/test_a
  export CHECK_OUT='unused exclusion: src/z.c:1:1: m'
  audit_function c_mutation_tests every_program
  [[ "${status}" -eq 1 ]]
  run tail -n 4 "${results}"
  [[ "${lines[0]}" == "unused exclusion: src/z.c:1:1: m" ]]
  local expected="reused 1 of 2 programs, unchanged since they passed"
  [[ "${lines[3]}" == "${expected}" ]]
}

# Covers: mutation-build-reuse R13
@test "the built count comes after the equivalent-mutant lines and right before the unknown-inputs lines, whatever else the check prints" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b src/b.c\ncore/test_c src/c.c'
  export UNKNOWN='core/test_c recorder status 1' PLAN_OUT=$'core/test_a key-a\n'
  export CHECK_OUT='unused exclusion: src/z.c:1:1: m'
  audit_function c_mutation_tests every_program
  [[ "${status}" -eq 0 ]]
  run tail -n 5 "${results}"
  [[ "${lines[0]}" == "unused exclusion: src/z.c:1:1: m" ]]
  [[ "${lines[1]}" == "built 2 of 3 programs, the rest unchanged since they were built" ]]
  [[ "${lines[2]}" == "inputs unknown: core/test_c: recorder status 1" ]]
  [[ "${lines[3]}" == "inputs unknown for 1 of 3 programs" ]]
  [[ "${lines[4]}" == "reused 0 of 3 programs, unchanged since they passed" ]]
}

# Covers: mutation-build-reuse R13
@test "the built count includes the programs whose build failed, and is 0 when every build is reused" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b src/b.c'
  export PLAN_OUT=$'core/test_a key-a\n' FAILING_PROGRAM=core/test_b
  audit_function c_mutation_tests every_program
  [[ "${status}" -eq 1 ]]
  grep -qx 'built 1 of 2 programs, the rest unchanged since they were built' "${results}"
  export PLAN_OUT=$'core/test_a key-a\ncore/test_b key-b\n'
  unset FAILING_PROGRAM
  : >"${results}"
  audit_function c_mutation_tests every_program
  grep -qx 'built 0 of 2 programs, the rest unchanged since they were built' "${results}"
}

# Covers: mutation-build-reuse R9, R13
@test "when the plan fails every program is built, and the built count says so" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b src/b.c'
  export PLAN_FAILS=1
  audit_function c_mutation_tests every_program
  [[ "${status}" -eq 0 ]]
  grep -qx 'built 2 of 2 programs, the rest unchanged since they were built' "${results}"
}

# Covers: audit-unknown-inputs R1
@test "each program with unknown inputs has a line with its reason, in the order taken up" {
  export LISTING=$'sys/test_a src/a.c\ncore/test_b src/b.c\nudev-device/test_device src/d.c'
  export UNKNOWN=$'sys/test_a cannot trace process\nudev-device/test_device cannot trace process'
  audit_function c_mutation_tests every_program
  [[ "${status}" -eq 0 ]]
  [[ "$(<"${results}")" == "result for sys/test_a
result for core/test_b
result for udev-device/test_device
built 3 of 3 programs, the rest unchanged since they were built
inputs unknown: sys/test_a: cannot trace process
inputs unknown: udev-device/test_device: cannot trace process
inputs unknown for 2 of 3 programs
reused 0 of 3 programs, unchanged since they passed" ]]
}

# Runs the check with core/test_a's inputs unknown and the stand-in variable
# named by $1 failing core/test_a after its recording: its line stays.
failing_after_recording_keeps_line() {
  export LISTING=$'core/test_a src/a.c\ncore/test_b src/b.c'
  export UNKNOWN='core/test_a timed out' "$1=core/test_a"
  audit_function c_mutation_tests every_program
  [[ "${status}" -eq 1 ]]
  [[ "$(<"${results}")" == "result for core/test_b
built 2 of 2 programs, the rest unchanged since they were built
inputs unknown: core/test_a: timed out
inputs unknown for 1 of 2 programs
reused 0 of 2 programs, unchanged since they passed" ]]
}

# Covers: audit-unknown-inputs R1, R3
@test "a program whose mutation fails after its recording keeps its line" {
  failing_after_recording_keeps_line FAILING_AFTER
}

# Covers: audit-unknown-inputs R1, R3
@test "a program whose scoring fails after its recording keeps its line" {
  failing_after_recording_keeps_line SCORER_FAILS
}

# Covers: audit-unknown-inputs R3
@test "a program whose step fails before its recording has no line" {
  export LISTING='core/test_a src/a.c'
  export UNKNOWN='core/test_a timed out' FAILING_PROGRAM=core/test_a
  audit_function c_mutation_tests every_program
  [[ "${status}" -eq 1 ]]
  [[ "$(<"${results}")" == "built 1 of 1 programs, the rest unchanged since they were built
inputs unknown for 0 of 1 programs
reused 0 of 1 programs, unchanged since they passed" ]]
}

# Covers: audit-unknown-inputs R1
@test "the step prints the reason after its key when the recorder says unknown" {
  INPUTS="unknown cannot trace process" RECORDER_STATUS=3 run mull_program core/test_a
  [[ "${lines[1]}" == "key -" ]]
  [[ "${lines[2]}" == "unknown cannot trace process" ]]
}

# Covers: audit-unknown-inputs R2
@test "the step's reason is the recorder's status when it fails any other way, 0 and 3 included" {
  INPUTS="" RECORDER_STATUS=1 run mull_program core/test_a
  [[ "${status}" -eq 0 ]]
  [[ "${lines[1]}" == "key -" ]]
  [[ "${lines[2]}" == "unknown recorder status 1" ]]
  INPUTS="digest" RECORDER_STATUS=3 run mull_program core/test_a
  [[ "${status}" -eq 0 ]]
  [[ "${lines[1]}" == "key -" ]]
  [[ "${lines[2]}" == "unknown recorder status 3" ]]
  INPUTS="no inputs word" RECORDER_STATUS=0 run mull_program core/test_a
  [[ "${status}" -eq 0 ]]
  [[ "${lines[1]}" == "key -" ]]
  [[ "${lines[2]}" == "unknown recorder status 0" ]]
}

# Covers: audit-unknown-inputs R5
@test "the unknown-inputs count comes right before the reuse count" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b src/b.c\ncore/test_c src/c.c'
  export UNKNOWN='core/test_c recorder status 1'
  audit_function c_mutation_tests every_program
  [[ "${status}" -eq 0 ]]
  run tail -n 3 "${results}"
  [[ "${lines[0]}" == "inputs unknown: core/test_c: recorder status 1" ]]
  [[ "${lines[1]}" == "inputs unknown for 1 of 3 programs" ]]
  [[ "${lines[2]}" == "reused 0 of 3 programs, unchanged since they passed" ]]
}

# Covers: audit-unknown-inputs R6
@test "the unknown-inputs lines are printed when the check fails, and not when it stops early" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b src/b.c'
  export UNKNOWN='core/test_a timed out' FAILING_PROGRAM=core/test_b
  audit_function c_mutation_tests every_program
  [[ "${status}" -eq 1 ]]
  run tail -n 3 "${results}"
  [[ "${lines[0]}" == "inputs unknown: core/test_a: timed out" ]]
  [[ "${lines[1]}" == "inputs unknown for 1 of 2 programs" ]]
  : >"${results}"
  export LIST_FAILS=1
  audit_function c_mutation_tests every_program
  [[ ! -s "${results}" ]]
}

# Covers: gate-speed-3 R35
@test "no reuse count is printed when the listing fails" {
  export LIST_FAILS=1
  audit_function c_mutation_tests every_program
  [[ "${status}" -eq 1 ]]
  [[ ! -s "${results}" ]]
}

# Covers: gate-speed-3 R35
@test "no reuse count is printed when no program has a source" {
  export LISTING=$'core/test_a -'
  audit_function c_mutation_tests every_program
  [[ "${status}" -eq 1 ]]
  [[ ! -s "${results}" ]]
}

# Covers: gate-speed-3 R35
@test "no reuse count is printed when MUTATION_PROGRAMS names no program" {
  export LISTING='core/test_a src/a.c'
  export MUTATION_PROGRAMS='core/test_nope'
  audit_function c_mutation_tests every_program
  [[ "${status}" -eq 1 ]]
  [[ ! -s "${results}" ]]
}

# Covers: audit-unknown-inputs R1
@test "the reason of an unknown-inputs program stays out of its scoring's key" {
  export LISTING='core/test_a src/a.c'
  export UNKNOWN='core/test_a timed out'
  audit_function c_mutation_tests every_program
  [[ "${status}" -eq 0 ]]
  run steps 'scorer'
  [[ "${#lines[@]}" -eq 1 ]]
  [[ "${lines[0]}" == *" src/a.c - " ]]
}

# Covers: gate-speed R12
@test "the key the program's step printed goes to its scoring" {
  export LISTING='core/test_a src/a.c'
  audit_function c_mutation_tests every_program
  [[ "${status}" -eq 0 ]]
  run steps 'scorer'
  [[ "${#lines[@]}" -eq 1 ]]
  [[ "${lines[0]}" == *" the-key "* ]]
}

# Covers: two-instances R20, R21, R22, R27
@test "each program's step is a mutation step of nine arguments, and its score a scorer step" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b src/b.c'
  export PLAN_OUT=$'core/test_a key-a\ncore/test_b -\n'
  audit_function c_mutation_tests every_program
  [[ "${status}" -eq 0 ]]
  run program_steps
  [[ "${#lines[@]}" -eq 2 ]]
  [[ "${lines[0]}" == *" sh core/test_a src/a.c clang-18 -fpass-plugin="* ]]
  [[ "${lines[1]}" == *" sh core/test_b src/b.c clang-18 -fpass-plugin="* ]]
  for line in "${lines[@]}"; do
    [[ "${line}" == *" 30000 80 /os/tests/org.solibre.init/equivalent-mutants.txt tests/scripts/a.bats image0 "* ]]
  done
  [[ "${lines[0]}" == *" image0 key-a " ]]
  [[ "${lines[1]}" == *" image0 - " ]]
  run steps 'scorer'
  [[ "${#lines[@]}" -eq 2 ]]
}

@test "the listing and the list check run in read-only steps, with every source" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b src/b.c'
  audit_function c_mutation_tests every_program
  run steps 'read-only'
  [[ "${#lines[@]}" -eq 2 ]]
  [[ "${lines[0]}" == *"_print-test-programs"* ]]
  [[ "${lines[1]}" == *"equivalent-mutants.txt src/a.c src/b.c "* ]]
}

# Covers: gui-toolchain Q1, R46
@test "a C++ program is built with the C++ compiler of Mull's plugin" {
  export LISTING=$'core/test_a src/a.c\nudev-core/test_b src/b.cc'
  audit_function c_mutation_tests every_program
  [[ "${status}" -eq 0 ]]
  run program_steps
  [[ "${lines[0]}" == *" sh core/test_a src/a.c clang-18 -fpass-plugin="* ]]
  [[ "${lines[1]}" == *" sh udev-core/test_b src/b.cc clang++-18 -fpass-plugin="* ]]
}

# Covers: two-instances R5, R20
@test "the audit mounts no vendor folder, creates no volume and names no container or image of its own" {
  run grep -nE 'vendor_mounts|fill_vendor|vendor_ready|--mount|VOLPFX|OBJ_VOLUME|REPORT_VOLUME|container_name|run_name|dev_offline|docker ' "${audit}"
  [[ "${status}" -eq 1 ]]
}

@test "the Makefile maps each test program to the source its mutants score" {
  make -s _paths OBJ="${work}/obj" >/dev/null
  run make -s _print-test-programs OBJ="${work}/obj"
  [[ "${status}" -eq 0 ]]
  output=$'\n'"${output}"$'\n'
  [[ "${output}" == *$'\ncore/test_path src/org.solibre.init/core/path.c\n'* ]]
  [[ "${output}" == *$'\nsys/test_files src/org.solibre.init/sys/files.c\n'* ]]
  [[ "${output}" == *$'\nsteps/test_early_boot_steps src/org.solibre.init/steps/early-boot-steps.c\n'* ]]
}

# Covers: gui-toolchain Q1, R46
@test "the Makefile maps a C++ test program to the source its mutants score" {
  make -s _paths OBJ="${work}/obj" >/dev/null
  run make -s _print-test-programs OBJ="${work}/obj"
  [[ "${status}" -eq 0 ]]
  output=$'\n'"${output}"$'\n'
  [[ "${output}" == *$'\nudev-core/test_uevent src/org.solibre.udev/core/uevent.cc\n'* ]]
}

# Covers: desktop Q1
@test "the desktop's, Files' and the toolkit's new programs each score the source they test" {
  make -s _paths OBJ="${work}/obj" >/dev/null
  run make -s _print-test-programs OBJ="${work}/obj"
  [[ "${status}" -eq 0 ]]
  output=$'\n'"${output}"$'\n'
  [[ "${output}" == *$'\ntoolkit-api/test_menus src/org.solibre.toolkit/api/menu.cc\n'* ]]
  [[ "${output}" == *$'\ntoolkit-api/test_images src/org.solibre.toolkit/api/image.cc\n'* ]]
  [[ "${output}" == *$'\nfiles-browse/test_browser src/org.solibre.files/browse/core/browser.cc\n'* ]]
  [[ "${output}" == *$'\ndesktop-core/test_desktop_state src/org.solibre.desktop/core/desktop_state.cc\n'* ]]
  [[ "${output}" == *$'\ndesktop-render/test_run_desktop src/org.solibre.desktop/run_desktop.cc\n'* ]]
  [[ "${output}" == *$'\nfiles-render/test_run_files src/org.solibre.files/run_files.cc\n'* ]]
}

# Covers: desktop Q1
@test "every program of the desktop, Files or the toolkit has a source its mutants score, but those of headers alone" {
  make -s _paths OBJ="${work}/obj" >/dev/null
  run make -s _print-test-programs OBJ="${work}/obj"
  [[ "${status}" -eq 0 ]]
  local bare
  bare="$(grep -E '^(desktop|files|toolkit)-[a-z]+/[a-z_]+ -$' <<<"${output}" | cut -d' ' -f1 | tr '\n' ' ')"
  # Only the toolkit's test of its types, which are declarations, has none.
  [[ "${bare}" == "toolkit-core/test_types " ]]
}

@test "a test program with no source of its own prints a dash" {
  make -s _paths OBJ="${work}/obj" >/dev/null
  run make -s _print-test-programs OBJ="${work}/obj" \
    TEST_PROGRAMS=core/test_nothing_here
  [[ "${output}" == "core/test_nothing_here -" ]]
}

# Runs the script that builds and mutates one program, then, unless it said
# the program is unchanged since it passed, the one that scores it, with
# fakes for make, git, mull-runner, nproc and the Python that scores, which log
# their arguments to $CALLS. The fake git answers `diff` with $DIFF, which the
# key must ignore. The built program, its test data, the equivalent-mutant
# list and the scorer's hash hold $PROGRAM, $LIST and $SCORER, and the fake
# recorder (gate-speed-3 R27) prints $INPUTS and exits with $RECORDER_STATUS,
# 0 when it is unset; the fake scorer prints a score's line and the mutants that survived, and fails
# when $SCORE_FAILS is set. The step is given the image id $IMAGE and the
# planned key $PLANNED, `-` when unset, and the fake store's `take` fails when
# $TAKE_FAILS is set. The step's first line, built or reused, is left out of
# the output unless $KEEP_FIRST is set.
mull_program() {
  local obj=/os/build/obj/tests/mull out
  mkdir -p "${work}/venv" "$(dirname "${obj}/$1")"
  export FAKE_STORE="${work}/store"
  printf '%s' "${PROGRAM:-program}" >"${obj}/$1"
  printf '%s' "${LIST:-}" >"${work}/repo/list.txt"
  printf '%s\n' "${MULL_YML:-excludePaths: [tests]}" >"${work}/repo/mull.yml"
  for tool in make mull-runner git; do
    # shellcheck disable=SC2016 # The fake's shell expands these.
    printf '#!/bin/sh\necho "%s $*" >>"${CALLS}"\n[ "$1" != diff ] || echo "${DIFF:-}"\n[ "$1" != --version ] || echo "${RUNNER_VERSION:-}"\n[ "$1" != -C ] || sed "s/^/config: /" "${MULL_CONFIG}" >>"${CALLS}"\n' \
      "${tool}" >"${work}/bin/${tool}"
    chmod +x "${work}/bin/${tool}"
  done
  # The fake mull-runner also logs the sanitizer options it runs with.
  # shellcheck disable=SC2016 # The fake's shell expands these.
  printf '%s\n' 'echo "asan ASAN=${ASAN_OPTIONS-}" >>"${CALLS}"' \
    >>"${work}/bin/mull-runner"
  # shellcheck disable=SC2016 # The fake's shell expands these.
  printf '#!/bin/sh\necho "${NPROC:-8}"\n' >"${work}/bin/nproc"
  chmod +x "${work}/bin/nproc"
  # shellcheck disable=SC2016 # The fake's shell expands these.
  printf '#!/bin/sh\ncase "$*" in\n  *tools.inputtrace*) echo "inputtrace ASAN=${ASAN_OPTIONS:-} $*" >>"${CALLS}"; echo "${INPUTS:-inputs digest0}"; exit "${RECORDER_STATUS:-0}" ;;\n  *" take "*) echo "take $*" >>"${CALLS}"; [ -z "${TAKE_FAILS:-}" ]; exit $? ;;\n  *"records file"*) f="${FAKE_STORE}/$7/$8"; [ ! -f "${f}" ] || echo "${f}"; exit 0 ;;\n  *"records pass"*) mkdir -p "${FAKE_STORE}/$8"; cp "${10}" "${FAKE_STORE}/$8/"; exit 0 ;;\nesac\necho "score $*" >>"${CALLS}"\necho "%s: 90.0%% of 10 mutants"\necho "src/a.c:1:1: cxx_add_to_sub"\n[ -z "${SCORE_FAILS:-}" ]\n' \
    "$1" >"${work}/venv/python"
  chmod +x "${work}/venv/python"
  # shellcheck disable=SC1090
  (
    cd "${work}/repo" && source "${audit}" \
      && out="$(env PATH="${work}/bin:${PATH}" VENV="${work}/venv" \
        sh -c "${MULL_PROGRAM}" sh "$1" "${3:-src/a.c}" "${2:-clang-18}" 10000 80 \
        list.txt "${SCORER:-scorer}" "${IMAGE:-image0}" "${PLANNED:--}")" \
      && first="${out%%$'\n'*}" && out="${out#*$'\n'}" \
      && { [[ -z "${KEEP_FIRST:-}" ]] || printf '%s\n' "${first}"; } \
      && printf '%s\n' "${out}" \
      && if [[ "${out}" != unchanged$'\n'* ]]; then
        env PATH="${work}/bin:${PATH}" VENV="${work}/venv" \
          sh -c "${MULL_SCORE}" sh "$1" list.txt 80 "${3:-src/a.c}" \
          "$(sed -n '1s/^key //p' <<<"${out}")"
      fi
  )
}

@test "a program builds into the mutants folder Mull's step sees, its report apart" {
  run mull_program core/test_a
  [[ "${status}" -eq 0 ]]
  make_call="$(grep '^make ' "${CALLS}")"
  [[ "${make_call}" == *"TEST_OBJ=/os/build/obj/tests/mull "* ]]
  [[ "${make_call}" == *"TEST_PROGRAMS=core/test_a "* ]]
  [[ "${make_call}" == *" PRUNE_BEFORE_BUILD= "* ]]
  [[ "${make_call}" != *" OBJ="* ]]
  runner="$(grep '^mull-runner --workers' "${CALLS}")"
  [[ "${runner}" == *" /os/build/obj/tests/mull/core/test_a "* ]]
  [[ "${runner}" == *"--report-dir /report/core_test_a "* ]]
}

# Covers: mutation-build-reuse R1, R12
@test "a planned program is taken from the store, not built, and then recorded and mutated as before" {
  KEEP_FIRST=1 PLANNED=program-key run mull_program core/test_a
  [[ "${status}" -eq 0 ]]
  grep -qx reused <<<"${output}"
  [[ "${output}" == *"not building core/test_a: unchanged since it was built"* ]]
  grep -qx 'take -m tools.store --store /store take --program-key program-key --exe /os/build/obj/tests/mull/core/test_a' "${CALLS}"
  run grep -c '^make ' "${CALLS}"
  [[ "${output}" -eq 0 ]]
  order="$(grep -oE '^(inputtrace|mull-runner --workers) ' "${CALLS}" | tr -d '\n')"
  [[ "${order}" == "inputtrace mull-runner --workers " ]]
}

# Covers: mutation-build-reuse R9
@test "a planned program whose take fails is built, as one with no plan" {
  KEEP_FIRST=1 PLANNED=program-key TAKE_FAILS=1 run mull_program core/test_a
  [[ "${status}" -eq 0 ]]
  grep -qx built <<<"${output}"
  [[ "${output}" != *"not building"* ]]
  grep -q '^make ' "${CALLS}"
  : >"${CALLS}"
  KEEP_FIRST=1 run mull_program core/test_a
  grep -qx built <<<"${output}"
  run grep -c ' take ' "${CALLS}"
  [[ "${output}" -eq 0 ]]
}

# Covers: mutation-build-reuse R2, R8
@test "a build records the units under the image, with as many jobs as Mull has workers" {
  IMAGE=sha256:image9 run mull_program core/test_a
  make_call="$(grep '^make ' "${CALLS}")"
  [[ "${make_call}" == *" UNIT_RECORDS_IMAGE=sha256:image9 "* ]]
  [[ "${make_call}" == "make -C /os -s -j 4 "* ]]
  : >"${CALLS}"
  NPROC=2 run mull_program core/test_a
  [[ "$(grep '^make ' "${CALLS}")" == "make -C /os -s -j 2 "* ]]
}

# Covers: two-instances R27
@test "Mull runs as many workers as the step has processors, or four when it has more" {
  NPROC=16 run mull_program core/test_a
  [[ "${status}" -eq 0 ]]
  grep -q '^mull-runner --workers 4 ' "${CALLS}"
  : >"${CALLS}"
  PROGRAM=other NPROC=2 run mull_program core/test_a
  [[ "${status}" -eq 0 ]]
  grep -q '^mull-runner --workers 2 ' "${CALLS}"
}

# Covers: scene-workers Q1
@test "the config names the one source, or each of the sources joined by commas" {
  run mull_program core/test_a clang-18 src/org.x/a.cc
  [[ "${status}" -eq 0 ]]
  grep -qx 'config:   - src/org\\.x/a\\.cc' "${CALLS}"
  [[ "$(grep -c '^config:   - ' "${CALLS}")" -eq 1 ]]
  : >"${CALLS}"
  run mull_program core/test_a clang-18 build/obj/p/b.cc,build/obj/p/c.cc
  [[ "${status}" -eq 0 ]]
  grep -qx 'config:   - build/obj/p/b\\.cc' "${CALLS}"
  grep -qx 'config:   - build/obj/p/c\\.cc' "${CALLS}"
  [[ "$(grep -c '^config:   - ' "${CALLS}")" -eq 2 ]]
  grep -q '^score .* build/obj/p/b.cc,build/obj/p/c.cc$' "${CALLS}"
}

@test "the runner is the step's command, so every process of the step ends with it" {
  # shellcheck disable=SC1090
  source "${audit}"
  [[ "${MULL_PROGRAM}" == *$'\n  exec mull-runner '* ]]
  [[ "${MULL_PROGRAM}" != *"mull_score.py"* ]]
  [[ "${MULL_SCORE}" == *"mull_score.py score"* ]]
}

# Covers: two-instances R27
@test "the program makes no clean-up of old objects: the mutants folder it builds in is emptied before it runs" {
  # shellcheck disable=SC1090
  source "${audit}"
  [[ "${MULL_PROGRAM}" != *gcda* ]]
}

# Covers: gui-toolchain R46
@test "a program's compiler is given for both languages, the kind choosing one" {
  run mull_program udev-core/test_a "clang++-18 -g"
  [[ "${status}" -eq 0 ]]
  make_call="$(grep '^make ' "${CALLS}")"
  [[ "${make_call}" == *"TEST_CC=clang++-18 -g "* ]]
  [[ "${make_call}" == *"TEST_CXX=clang++-18 -g "* ]]
}

# Covers: test-scaffolding R32
@test "the Mull key is the same for the same config and ignores the diff" {
  DIFF=one mull_program core/test_a
  DIFF=one mull_program core/test_a
  DIFF=two mull_program core/test_a
  mapfile -t keys < <(grep '^make ' "${CALLS}" \
    | sed 's/.*TEST_CC_KEY=\([0-9a-f]*\).*/\1/')
  [[ "${#keys[@]}" -eq 3 ]]
  [[ "${keys[0]}" =~ ^[0-9a-f]{64}$ ]]
  [[ "${keys[0]}" == "${keys[1]}" ]]
  [[ "${keys[0]}" == "${keys[2]}" ]]
}

# Covers: test-scaffolding R32
@test "the Mull key changes with the Mull config" {
  mull_program core/test_a
  MULL_YML=$'excludePaths:\n  - other' mull_program core/test_a
  mapfile -t keys < <(grep '^make ' "${CALLS}" \
    | sed 's/.*TEST_CC_KEY=\([0-9a-f]*\).*/\1/')
  [[ "${keys[0]}" != "${keys[1]}" ]]
}

# Covers: test-scaffolding R32
@test "the Mull key changes with the plugin's content and the runner's version" {
  printf 'one' >"${work}/plugin"
  cc="clang-18 -fpass-plugin=${work}/plugin"
  mull_program core/test_a "${cc}"
  RUNNER_VERSION=2 mull_program core/test_a "${cc}"
  printf 'two' >"${work}/plugin"
  mull_program core/test_a "${cc}"
  mapfile -t keys < <(grep '^make ' "${CALLS}" \
    | sed 's/.*TEST_CC_KEY=\([0-9a-f]*\).*/\1/')
  [[ "${#keys[@]}" -eq 3 ]]
  [[ "${keys[0]}" != "${keys[1]}" ]]
  [[ "${keys[0]}" != "${keys[2]}" ]]
  [[ "${keys[1]}" != "${keys[2]}" ]]
}

# Prints the Mull key for a source and a compiler as the step computed it
# before MULL_KEY (the inline snippet), writing the config into the folder $1.
old_mull_key() {
  local work="$1" source="$2" cc="$3" plugin
  {
    cat mull.yml
    printf "includePaths:\n"
    printf "%s\n" "${source}" | tr "," "\n" | sed "s/\./\\\\./g; s/^/  - /"
  } \
    >"${work}/mull.yml"
  plugin="$(printf "%s" "${cc}" | sed -n "s/.*-fpass-plugin=\([^ ]*\).*/\1/p")"
  {
    cat "${work}/mull.yml"
    mull-runner --version
    test -z "${plugin}" || sha256sum "${plugin}"
  } \
    | sha256sum | cut -d" " -f1
}

# Prints the same through MULL_KEY's functions, whose text is in the variable
# MULL_KEY_TEXT, writing into the folder $1. It does not source the audit,
# which kcov's shell can't in `bash -c`, where BASH_SOURCE is unset.
new_mull_key() {
  local work="$1" source="$2" cc="$3" plugin tools
  eval "${MULL_KEY_TEXT}"
  plugin="$(mull_plugin "${cc}")"
  tools="$(mull_tools "${plugin}")"
  mull_key "${source}" "${work}" "${tools}"
}

# Computes the old and the new key for the source $1 and the compiler $2, each
# into a folder of its own, and checks the keys and the configs are the same.
same_mull_key() {
  local old new
  mkdir -p "${work}/old" "${work}/new"
  printf '%s\n' 'excludePaths: [tests]' >"${work}/repo/mull.yml"
  printf '#!/bin/sh\necho "mull 18"\n' >"${work}/bin/mull-runner"
  chmod +x "${work}/bin/mull-runner"
  old="$(cd "${work}/repo" && PATH="${work}/bin:${PATH}" \
    bash -c "$(declare -f old_mull_key); old_mull_key \"\$@\"" _ "${work}/old" "$1" "$2")"
  new="$(cd "${work}/repo" && PATH="${work}/bin:${PATH}" MULL_KEY_TEXT="${MULL_KEY}" \
    bash -c "$(declare -f new_mull_key); new_mull_key \"\$@\"" _ "${work}/new" "$1" "$2")"
  [[ "${old}" =~ ^[0-9a-f]{64}$ ]]
  [[ "${new}" == "${old}" ]]
  cmp "${work}/old/mull.yml" "${work}/new/mull.yml"
}

# Covers: mutation-build-reuse R5, R6
@test "mull_key prints the key the inline code printed, and writes the same config, for one source and joined ones" {
  # shellcheck disable=SC1090
  source "${audit}"
  printf 'plugin' >"${work}/plugin"
  same_mull_key src/org.x/a.c "clang-18 -fpass-plugin=${work}/plugin -g"
  same_mull_key build/obj/p/b.cc,build/obj/p/c.cc "clang++-18 -fpass-plugin=${work}/plugin"
  same_mull_key src/a.c "clang-18"
}

# Covers: mutation-build-reuse R6
@test "the program's step begins with MULL_KEY" {
  # shellcheck disable=SC1090
  source "${audit}"
  [[ "${MULL_PROGRAM}" == "${MULL_KEY}"* ]]
}

# Runs PLAN_BUILDS for the image image0, the compilers with and without a
# plugin file and the pairs of programs and sources given, with fakes for make,
# mull-runner and the Python of the store, which log their arguments to
# $CALLS. The fake make prints its arguments, as the builds it describes. The
# fake store keeps the keys and builds files it is given, and prints $PLAN_OUT
# and fails when $PLAN_FAILS is set.
plan_script() {
  mkdir -p "${work}/venv"
  export FAKE_WORK="${work}"
  printf '%s\n' 'excludePaths: [tests]' >"${work}/repo/mull.yml"
  cat >"${work}/bin/make" <<'FAKE'
#!/bin/sh
echo "make $*" >>"${CALLS}"
echo "described $*"
FAKE
  printf '%s\n' '#!/bin/sh' 'echo "mull 18"' >"${work}/bin/mull-runner"
  cat >"${work}/venv/python" <<'FAKE'
#!/bin/sh
echo "python $*" >>"${CALLS}"
while [ "$#" -gt 0 ]; do
  case "$1" in
    --keys) cp "$2" "${FAKE_WORK}/keys" ;;
    --builds) cp "$2" "${FAKE_WORK}/builds" ;;
  esac
  shift
done
[ -z "${PLAN_FAILS:-}" ] || exit 1
printf '%s' "${PLAN_OUT:-}"
FAKE
  chmod +x "${work}/bin/make" "${work}/bin/mull-runner" "${work}/venv/python"
  printf 'plugin' >"${work}/plugin"
  # shellcheck disable=SC1090
  (
    cd "${work}/repo" && source "${audit}" \
      && env PATH="${work}/bin:${PATH}" VENV="${work}/venv" \
        sh -c "${PLAN_BUILDS}" sh image0 \
        "clang-18 -fpass-plugin=${work}/plugin" "clang++-18" "$@"
  )
}

# Covers: mutation-build-reuse R1, R6
@test "the plan step writes each program's Mull key, as its build computes it" {
  run plan_script core/test_a src/a.c udev/test_b src/b.cc \
    core/test_c src/org.x/c.c,src/d.c
  [[ "${status}" -eq 0 ]]
  mkdir -p "${work}/old"
  local cc="clang-18 -fpass-plugin=${work}/plugin" key
  {
    for pair in "core/test_a src/a.c ${cc}" "udev/test_b src/b.cc clang++-18" \
      "core/test_c src/org.x/c.c,src/d.c ${cc}"; do
      read -r program source compiler <<<"${pair}"
      key="$(cd "${work}/repo" && PATH="${work}/bin:${PATH}" \
        old_mull_key "${work}/old" "${source}" "${compiler}")"
      echo "${program} ${key}"
    done
  } >"${work}/expected"
  cmp "${work}/expected" "${work}/keys"
}

# Covers: mutation-build-reuse R1
@test "the plan step describes the builds of each compiler's programs, then plans from them" {
  run plan_script core/test_a src/a.c udev/test_b src/b.cc core/test_c src/c.c
  [[ "${status}" -eq 0 ]]
  mapfile -t calls <"${CALLS}"
  [[ "${#calls[@]}" -eq 3 ]]
  local plugin="clang-18 -fpass-plugin=${work}/plugin"
  local common="make -C /os -s _print-test-builds TESTDIR="
  [[ "${calls[0]}" == "${common}"*" TEST_OBJ=/os/build/obj/tests/mull PRUNE_BEFORE_BUILD= TEST_PROGRAMS=core/test_a core/test_c TEST_CC=${plugin} TEST_CXX=${plugin}" ]]
  [[ "${calls[1]}" == "${common}"*" TEST_OBJ=/os/build/obj/tests/mull PRUNE_BEFORE_BUILD= TEST_PROGRAMS=udev/test_b TEST_CC=clang++-18 TEST_CXX=clang++-18" ]]
  [[ "${calls[2]}" == "python -m tools.store --store /store plan --image image0 --root /os --keys "*" --builds "* ]]
  [[ "$(grep -c '^described ' "${work}/builds")" -eq 2 ]]
}

# Covers: mutation-build-reuse R1
@test "the plan step prints the store's plan and fails when it fails" {
  PLAN_OUT=$'core/test_a key-a\ncore/test_b -\n' run plan_script core/test_a src/a.c
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == $'core/test_a key-a\ncore/test_b -' ]]
  PLAN_FAILS=1 run plan_script core/test_a src/a.c
  [[ "${status}" -ne 0 ]]
}

# Covers: mutation-build-reuse R1, R9
@test "plan_builds fills planned from one step, timed as planning builds, and a program the plan leaves out is built" {
  export PLAN_OUT=$'core/test_a key-a\ncore/test_b -\n'
  audit_function plan_case core/test_a core/test_b core/test_c
  [[ "${status}" -eq 0 ]]
  grep -Eq "^${STAMP} start: planning builds$" <<<"${output}"
  grep -Eq "^${STAMP} ok: planning builds \([0-9]+ s\)$" <<<"${output}"
  [[ "${output}" == *$'\ncore/test_a key-a\ncore/test_b -\ncore/test_c -' ]]
  run steps mutation
  [[ "${#lines[@]}" -eq 1 ]]
  [[ "${lines[0]}" == *" sh image0 clang-18 -fpass-plugin="*" clang++-18 -fpass-plugin="*" core/test_a src/test_a.c core/test_b src/test_b.c core/test_c src/test_c.c " ]]
}

# Covers: mutation-build-reuse R9
@test "a failed plan step says so, and every program is built" {
  export PLAN_FAILS=1 PLAN_OUT='core/test_a key-a'
  audit_function plan_case core/test_a core/test_b
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"could not plan the builds; building every program"* ]]
  [[ "${output}" == *$'\ncore/test_a -\ncore/test_b -' ]]
}

# A program's inputs are the paths its recording run used inside the checkout
# (R30), so a library the build made, which a test program loads, must lie
# there for its content to count in the key.
# Covers: gate-speed-3 R30
@test "every native prefix the Makefile sets lies inside the checkout" {
  run grep -E '_NATIVE_PREFIX[[:space:]]*:?=' Makefile
  [[ "${status}" -eq 0 ]]
  local line
  while IFS= read -r line; do
    [[ "${line}" =~ :?=[[:space:]]*\$\$?\(CURDIR\)/ ]] || {
      echo "not under CURDIR: ${line}"
      false
    }
  done <<<"${output}"
}

# Covers: gate-speed R12
@test "a program that passed isn't mutated again while nothing changed" {
  run mull_program core/test_a
  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" =~ ^key\ [0-9a-f]{64}$ ]]
  [[ "$(cat "${work}/store/${lines[0]#key }/lines")" == *"core/test_a: 90.0% of 10 mutants"* ]]
  : >"${CALLS}"
  run mull_program core/test_a
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "unchanged
core/test_a: 90.0% of 10 mutants
src/a.c:1:1: cxx_add_to_sub" ]]
  grep -q '^make ' "${CALLS}"
  run grep -c -e '^mull-runner --workers' -e '^score ' "${CALLS}"
  [[ "${output}" -eq 0 ]]
}

# Covers: gate-speed-3 R12, R27, R29
@test "a program's inputs are recorded after its build, unmutated and apart from Mull's runs" {
  ASAN_OPTIONS=abort_on_error=1 run mull_program core/test_a
  [[ "${status}" -eq 0 ]]
  make_call="$(grep '^make ' "${CALLS}")"
  [[ "${make_call}" == *" _references"* ]]
  [[ "${make_call}" != *test-data.sum* ]]
  recorder="$(grep '^inputtrace ' "${CALLS}")"
  [[ "${recorder}" == *"ASAN=abort_on_error=1:detect_leaks=0 "* ]]
  [[ "${recorder}" == *" -m tools.inputtrace --root /os --limit-ms 30000 -- /os/build/obj/tests/mull/core/test_a "* ]]
  order="$(grep -oE '^(make|inputtrace|mull-runner --workers) ' "${CALLS}" | tr -d '\n')"
  [[ "${order}" == "make inputtrace mull-runner --workers " ]]
  runner="$(grep '^mull-runner --workers' "${CALLS}")"
  [[ "${runner}" != *tools.inputtrace* ]]
  # Mull's own runs keep leak detection: only the recorder's run turns it off.
  [[ "$(grep -c '^asan ASAN=abort_on_error=1$' "${CALLS}")" -ge 1 ]]
  run grep 'detect_leaks=0' <(grep '^asan ' "${CALLS}")
  [[ "${status}" -ne 0 ]]
}

# Covers: gate-speed-3 R12
@test "the digest the recorder prints is in the key, and the same digest keeps the record" {
  INPUTS="inputs aaa" run mull_program core/test_a
  [[ "${output}" == key* ]]
  INPUTS="inputs aaa" run mull_program core/test_a
  [[ "${output}" == unchanged* ]]
  : >"${CALLS}"
  INPUTS="inputs bbb" run mull_program core/test_a
  [[ "${output}" == key* ]]
  grep -q '^mull-runner --workers' "${CALLS}"
}

# Covers: gate-speed-3 R13, R28, audit-unknown-inputs R4
@test "a program whose inputs are unknown says why, is mutated with key -, and every time" {
  INPUTS="unknown timed out" RECORDER_STATUS=3 run mull_program core/test_a
  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == "inputs of core/test_a unknown: timed out" ]]
  [[ "${lines[1]}" == "key -" ]]
  grep -q '^mull-runner --workers' "${CALLS}"
  : >"${CALLS}"
  INPUTS="unknown timed out" RECORDER_STATUS=3 run mull_program core/test_a
  [[ "${lines[1]}" == "key -" ]]
  grep -q '^mull-runner --workers' "${CALLS}"
}

# Covers: gate-speed-3 R28, audit-unknown-inputs R4
@test "a recorder that fails any other way is reported by its status, and the program is mutated" {
  INPUTS="" RECORDER_STATUS=7 run mull_program core/test_a
  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == "inputs of core/test_a unknown: recorder status 7" ]]
  [[ "${lines[1]}" == "key -" ]]
  grep -q '^mull-runner --workers' "${CALLS}"
}

# Covers: gate-speed-3 R13
@test "a program with unknown inputs that passes leaves no record" {
  INPUTS="unknown exit 1" RECORDER_STATUS=3 run mull_program core/test_a
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"core/test_a: 90.0% of 10 mutants"* ]]
  [[ "$(find "${work}/store" -type f 2>/dev/null | wc -l)" -eq 0 ]]
}

# Covers: gate-speed R12
@test "each thing a program's score depends on mutates it again" {
  local change
  for change in PROGRAM=other INPUTS=inputs\ other LIST=other SCORER=other \
    MULL_YML=excludePaths:\ [other] SOURCE=src/b.c; do
    run mull_program core/test_a
    [[ "${output}" == unchanged* || "${output}" == key* ]]
    run mull_program core/test_a
    [[ "${output}" == unchanged* ]]
    : >"${CALLS}"
    if [[ "${change}" == SOURCE=* ]]; then
      run mull_program core/test_a clang-18 "${change#SOURCE=}"
    else
      export "${change?}"
      run mull_program core/test_a
      unset "${change%%=*}"
    fi
    [[ "${status}" -eq 0 ]]
    [[ "${output}" == key* ]] || {
      echo "${change} did not mutate again"
      false
    }
    grep -q '^mull-runner --workers' "${CALLS}"
  done
}

# Covers: gate-speed R12
@test "a program that fails is mutated again, and leaves no record" {
  run mull_program core/test_a
  records="$(find "${work}/store" -type f | wc -l)"
  [[ "${records}" -eq 1 ]]
  PROGRAM=other SCORE_FAILS=1 run mull_program core/test_a
  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *"core/test_a: 90.0% of 10 mutants"* ]]
  [[ "$(find "${work}/store" -type f | wc -l)" -eq "${records}" ]]
  : >"${CALLS}"
  PROGRAM=other SCORE_FAILS=1 run mull_program core/test_a
  [[ "${output}" == key* ]]
  grep -q '^mull-runner --workers' "${CALLS}"
}

# Covers: gui-toolchain R14, two-instances R20
@test "the build-output tests start from a settled build: the digests touched in a tree step, the build remade, then the tests in a make step" {
  audit_function build_outputs
  [[ "${status}" -eq 0 ]]
  run grep -nE 'touch|^make build|bats tests/build' "${LOG}"
  [[ "${#lines[@]}" -eq 3 ]]
  [[ "${lines[0]}" == *"step tree -- sh -c touch /os/build/obj/digests/* " ]]
  [[ "${lines[1]}" == *"make build" ]]
  [[ "${lines[2]}" == *"step make -- bats tests/build " ]]
}

# Covers: gui-toolchain R17
@test "udev imports checks the library the build made, in a make step" {
  audit_function udev_imports
  [[ "${status}" -eq 0 ]]
  run steps 'make'
  [[ "${output}" == "step make -- make -s _udev-imports " ]]
}

# Covers: gui-toolchain R17
@test "udev imports fails when the check does" {
  export UDEV_IMPORTS_FAIL=1
  audit_function udev_imports
  [[ "${status}" -eq 1 ]]
}

# Covers: gui-toolchain R17
@test "udev imports runs after the build outputs, before the disk manifest" {
  run grep -nE "^  check '(build outputs|udev imports|helper imports|disk manifest)'" "${audit}"
  [[ "${lines[0]}" == *"check 'build outputs'"* ]]
  [[ "${lines[1]}" == *"check 'udev imports'"* ]]
  [[ "${lines[2]}" == *"check 'helper imports'"* ]]
  [[ "${lines[3]}" == *"check 'disk manifest'"* ]]
}

# Covers: gui-toolchain Q1, Q2; display-core Q1, Q6
@test "c++ edges runs the Makefile's lint of the target-library files of gui-check and the display core, in a make step" {
  audit_function cxx_edges
  [[ "${status}" -eq 0 ]]
  run steps 'make'
  [[ "${output}" == "step make -- make -s _lint-gui-check _lint-display " ]]
}

# Covers: gui-toolchain Q1, Q2
@test "c++ edges fails when a tool does" {
  export CXX_EDGES_FAIL=1
  audit_function cxx_edges
  [[ "${status}" -eq 1 ]]
}

# Covers: fuzz-memory R8, R3
@test "fuzz runs the fuzz runner in one make step, with the store and the short commit" {
  export HEAD_COMMIT=abc123def456
  audit_function fuzz
  [[ "${status}" -eq 0 ]]
  run steps 'make'
  [[ "${output}" == "step make -- /opt/solibre-python/bin/python -m tools.fuzzcheck --store /store --commit abc123def456 " ]]
}

# Covers: fuzz-memory R8
@test "fuzz passes each fuzz setting that is set, by --env, and no other" {
  export FUZZ_ALL=1 FUZZ_BUDGET=300 FUZZ_TIME=10
  audit_function fuzz
  [[ "${status}" -eq 0 ]]
  run steps 'make'
  [[ "${output}" == "step make --env FUZZ_ALL=1 --env FUZZ_BUDGET=300 --env FUZZ_TIME=10 -- "* ]]
  unset FUZZ_ALL FUZZ_TIME
  audit_function fuzz
  run steps 'make'
  [[ "${lines[1]}" == "step make --env FUZZ_BUDGET=300 -- "* ]]
}

# Covers: fuzz-memory R8, R7
@test "fuzz leaves out a setting that is empty, which the runner reads as unset" {
  export FUZZ_TIME='' FUZZ_ALL=''
  audit_function fuzz
  [[ "${status}" -eq 0 ]]
  run steps 'make'
  [[ "${output}" == "step make -- /opt/"* ]]
}

# Covers: fuzz-memory R18
@test "fuzz puts the runner's result lines in the audit's results" {
  export FUZZ_OUT=$'fuzz_a: replayed 3 inputs, unchanged since it passed at abc\n'
  audit_function fuzz
  [[ "${status}" -eq 0 ]]
  [[ "$(<"${results}")" == "fuzz_a: replayed 3 inputs, unchanged since it passed at abc" ]]
}

# Covers: fuzz-memory R16
@test "fuzz makes no other step: the Makefile runs no harness" {
  audit_function fuzz
  run grep -c '^step' "${LOG}"
  [[ "${output}" -eq 1 ]]
}

# Covers: display-core Q2
@test "fuzz fails when a harness does" {
  export FUZZ_FAILS=1
  audit_function fuzz
  [[ "${status}" -eq 1 ]]
}

# Covers: text-editor Q3
@test "text area speed builds and runs the measurement in one make step" {
  audit_function text_area_speed
  [[ "${status}" -eq 0 ]]
  run steps 'make'
  [[ "${output}" == "step make -- make -s _text-area-speed " ]]
}

# Covers: text-editor Q3
@test "text area speed puts the measurement's figures in the audit's results" {
  export SPEED_OUT=$'text-area-speed: prose key p95 1.70 ms (limit 33.00 ms)\n'
  audit_function text_area_speed
  [[ "${status}" -eq 0 ]]
  [[ "$(<"${results}")" == "text-area-speed: prose key p95 1.70 ms (limit 33.00 ms)" ]]
}

# Covers: text-editor Q3
@test "text area speed fails when a figure is over its target" {
  export SPEED_FAILS=1
  audit_function text_area_speed
  [[ "${status}" -eq 1 ]]
}

# Covers: text-editor Q3
@test "text area speed runs right after the fuzz check" {
  run grep -nE "^  check '(fuzz|text area speed|disk manifest)'" "${audit}"
  [[ "${lines[0]}" == *"check 'fuzz'"* ]]
  [[ "${lines[1]}" == *"check 'text area speed'"* ]]
  [[ "${lines[2]}" == *"check 'disk manifest'"* ]]
}

# Covers: seat-helper-split R5, R6
@test "helper imports checks each helper the build made, in a make step" {
  audit_function helper_imports
  [[ "${status}" -eq 0 ]]
  run steps 'make'
  [[ "${output}" == "step make -- make -s _device-helper-imports _process-helper-imports " ]]
}

# Covers: seat-helper-split R5, R6
@test "helper imports fails when the check does" {
  export HELPER_IMPORTS_FAIL=1
  audit_function helper_imports
  [[ "${status}" -eq 1 ]]
}

# Covers: gui-toolchain Q1, Q2
@test "c++ edges and fuzz run after the build outputs and the imports, before the disk manifest" {
  run grep -nE "^  check '(helper imports|c\+\+ edges|fuzz|disk manifest)'" "${audit}"
  [[ "${lines[0]}" == *"check 'helper imports'"* ]]
  [[ "${lines[1]}" == *"check 'c++ edges'"* ]]
  [[ "${lines[2]}" == *"check 'fuzz'"* ]]
  [[ "${lines[3]}" == *"check 'disk manifest'"* ]]
}

# Covers: gui-toolchain Q3, R25, two-instances R21, R22
@test "each libudev test program runs in a display step, from the gate's build" {
  export LISTING=$'core/test_a src/a.c\nudev-core/test_x src/x.cc\nudev-sys/test_y -'

  audit_function udev_tests_as_display

  [[ "${status}" -eq 0 ]]
  run steps 'display'
  [[ "${#lines[@]}" -eq 1 ]]
  [[ "${lines[0]}" == *" /os/build/obj/tests/gate udev-core/test_x udev-sys/test_y "* ]]
  [[ "${lines[0]}" != *"core/test_a"* ]]
}

# Covers: mutation-build-reuse R16
@test "the programs are made again first, in a make step, since the store may have trimmed the entries the gate's links name" {
  export LISTING=$'core/test_a src/a.c\nudev-core/test_x src/x.cc\nudev-sys/test_y -'

  audit_function udev_tests_as_display

  run grep -n -e '^step make' -e '^step display' "${LOG}"
  [[ "${#lines[@]}" -eq 2 ]]
  [[ "${lines[0]}" == *"step make -- make -s _c-test-programs PRUNE_BEFORE_BUILD= TEST_PROGRAMS=udev-core/test_x udev-sys/test_y " ]]
  [[ "${lines[1]}" == *"step display -- "* ]]
}

# Covers: mutation-build-reuse R16
@test "when making the programs fails, the check fails and runs none" {
  export LISTING=$'udev-core/test_x src/x.cc'
  export MAKE_PROGRAMS_FAIL=1

  audit_function udev_tests_as_display

  [[ "${status}" -eq 1 ]]
  run steps 'display'
  [[ "${#lines[@]}" -eq 0 ]]
}

# Covers: gui-toolchain Q3
@test "a libudev program that fails fails the check" {
  export LISTING=$'udev-core/test_x src/x.cc' DISPLAY_FAILS=1

  audit_function udev_tests_as_display

  [[ "${status}" -eq 1 ]]
}

# Covers: gui-toolchain Q3
@test "no libudev program to run fails the check and says so" {
  export LISTING=$'core/test_a src/a.c'

  audit_function udev_tests_as_display

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"no libudev test program"* ]]
  run steps 'display'
  [[ "${#lines[@]}" -eq 0 ]]
}

# Covers: gui-toolchain Q3
@test "a failed listing fails the check and runs nothing" {
  export LIST_FAILS=1

  audit_function udev_tests_as_display

  [[ "${status}" -eq 1 ]]
  run steps 'display'
  [[ "${#lines[@]}" -eq 0 ]]
}

# Runs the script of the step on programs that report what they were given, in
# a folder that stands for the checkout's.
display_script() {
  mkdir -p "${work}/programs/udev-core"
  for name in test_ok test_bad; do
    # shellcheck disable=SC2016 # The program's shell expands these.
    printf '#!/bin/sh\necho "$0 [$1] [$GCOV_PREFIX]" >>"%s/ran"\n[ -d "$1" ] && [ -d "$GCOV_PREFIX" ] && [ -w "$1" ] || exit 3\n[ "$0" != "%s/programs/udev-core/test_bad" ]\n' \
      "${work}" "${work}" >"${work}/programs/udev-core/${name}"
    chmod +x "${work}/programs/udev-core/${name}"
  done
  # shellcheck disable=SC1090
  (source "${audit}" && sh -c "${DISPLAY_TESTS}" sh "${work}/programs" "$@")
}

# Covers: gui-toolchain Q3
@test "the step's script gives each program a scratch folder and a coverage folder of its own, and runs them all" {
  run display_script udev-core/test_bad udev-core/test_ok

  [[ "${status}" -eq 1 ]]
  [[ "$(wc -l <"${work}/ran")" -eq 2 ]]
  [[ "$(sed -n 's/.*\[\(.*\)\] \[\(.*\)\]/\1/p' "${work}/ran" | sort -u | wc -l)" -eq 2 ]]
  [[ "$(sed -n 's/.*\[\(.*\)\] \[\(.*\)\]/\2/p' "${work}/ran" | sort -u | wc -l)" -eq 2 ]]
}

# Covers: gui-toolchain Q3
@test "the step's script passes when every program does" {
  run display_script udev-core/test_ok

  [[ "${status}" -eq 0 ]]
}

# Covers: gui-toolchain Q3
@test "the libudev programs run as the identity after the C mutation tests" {
  run grep -nE "^  check '(c mutation tests|udev tests as display)'" scripts/audit
  [[ "${lines[0]}" == *"check 'c mutation tests' c_mutation_tests changed_programs" ]]
  [[ "${lines[1]}" == *"check 'udev tests as display' udev_tests_as_display" ]]
}

# The step's script for the process helper, with a `setpriv` that records its
# options and runs the program, on programs that report what they were given.
helper_process_script() {
  mkdir -p "${work}/programs/process-helper-process" "${work}/fake"
  cat >"${work}/fake/setpriv" <<'SETPRIV'
#!/bin/sh
echo "$*" >>"${SETPRIV_LOG}"
while [ "${1#--}" != "$1" ]; do shift; done
exec "$@"
SETPRIV
  chmod +x "${work}/fake/setpriv"
  # shellcheck disable=SC2016 # The program's shell expands these.
  printf '#!/bin/sh\necho "$0 [$1]" >>"%s/ran"\n[ -w "$1" ] || exit 3\n[ "$0" != "%s/programs/process-helper-process/test_bad" ]\n' \
    "${work}" "${work}" >"${work}/programs/process-helper-process/test_ok"
  cp "${work}/programs/process-helper-process/test_ok" \
    "${work}/programs/process-helper-process/test_bad"
  chmod +x "${work}/programs/process-helper-process/"*
  # shellcheck disable=SC1090
  (
    source "${audit}"
    export SETPRIV_LOG="${work}/setpriv.log" PATH="${work}/fake:${PATH}"
    sh -c "${HELPER_PROCESS_TESTS}" sh "${work}/programs" "$@"
  )
}

# Covers: scene-workers R9, R10, R12
@test "the process helper's script runs each program as 65534 with only CAP_SETUID and CAP_SETGID, in a scratch folder anyone may write" {
  run helper_process_script process-helper-process/test_ok
  [[ "${status}" -eq 0 ]]
  run cat "${work}/setpriv.log"
  [[ "${output}" == "--reuid=65534 --regid=65534 --clear-groups --bounding-set=-all,+setuid,+setgid --inh-caps=-all,+setuid,+setgid --ambient-caps=-all,+setuid,+setgid "* ]]
}

# Covers: scene-workers R9, R10, R12
@test "the process helper's script runs every program and fails when one does" {
  run helper_process_script process-helper-process/test_bad process-helper-process/test_ok
  [[ "${status}" -eq 1 ]]
  [[ "$(wc -l <"${work}/ran")" -eq 2 ]]
}

# Covers: seat-helper-split R14, R30, two-instances R21
@test "the process-helper-process programs run in a helper step, from the gate's build" {
  export LISTING=$'core/test_a src/a.c\nprocess-helper-process/test_p src/p.cc\nprocess-helper-sys/test_q src/q.cc'

  audit_function process_helper_tests

  [[ "${status}" -eq 0 ]]
  run steps 'helper'
  [[ "${#lines[@]}" -eq 1 ]]
  [[ "${lines[0]}" == *" /os/build/obj/tests/gate process-helper-process/test_p " ]]
}

# Covers: seat-helper-split R14, R30
@test "a process-helper-process program that fails fails the check" {
  export LISTING=$'process-helper-process/test_p src/p.cc' HELPER_FAILS=1

  audit_function process_helper_tests

  [[ "${status}" -eq 1 ]]
}

# Covers: seat-helper-split R14, R30
@test "no process-helper-process program to run fails the check and says so" {
  export LISTING=$'core/test_a src/a.c'

  audit_function process_helper_tests

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"no process-helper-process test program"* ]]
}

# Covers: seat-helper-split R2, R30, two-instances R21
@test "the device-helper-folder programs run in a device step, from the gate's build" {
  export LISTING=$'core/test_a src/a.c\ndevice-helper-folder/test_f src/f.cc\ndevice-helper-sys/test_q src/q.cc'

  audit_function device_folder_tests

  [[ "${status}" -eq 0 ]]
  run steps 'device'
  [[ "${#lines[@]}" -eq 1 ]]
  [[ "${lines[0]}" == *" /os/build/obj/tests/gate device-helper-folder/test_f " ]]
}

# Covers: seat-helper-split R2, R30
@test "a device-helper-folder program that fails fails the check" {
  export LISTING=$'device-helper-folder/test_f src/f.cc' DEVICE_FAILS=1

  audit_function device_folder_tests

  [[ "${status}" -eq 1 ]]
}

# Covers: seat-helper-split R2, R30
@test "no device-helper-folder program to run fails the check and says so" {
  export LISTING=$'core/test_a src/a.c'

  audit_function device_folder_tests

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"no device-helper-folder test program"* ]]
}

# Covers: seat-helper-split R2, R30
@test "the device-helper-folder step's script gives each program a scratch folder of its own, and runs them all" {
  mkdir -p "${work}/programs/device-helper-folder"
  for name in test_ok test_bad; do
    # shellcheck disable=SC2016 # The program's shell expands these.
    printf '#!/bin/sh\necho "$0 [$1]" >>"%s/ran"\n[ -d "$1" ] || exit 3\n[ "$0" != "%s/programs/device-helper-folder/test_bad" ]\n' \
      "${work}" "${work}" >"${work}/programs/device-helper-folder/${name}"
    chmod +x "${work}/programs/device-helper-folder/${name}"
  done
  # A script file, not `bash -c`: under kcov `set -u` fails the `source` there.
  # shellcheck disable=SC2016 # The script's shell expands these.
  printf '%s\n' 'source "$1" && sh -c "${DEVICE_FOLDER_TESTS}" sh "$2" "${@:3}"' \
    >"${work}/folder-run.sh"
  run bash "${work}/folder-run.sh" \
    "${audit}" "${work}/programs" device-helper-folder/test_bad device-helper-folder/test_ok
  [[ "${status}" -eq 1 ]]
  [[ "$(wc -l <"${work}/ran")" -eq 2 ]]
}

# Covers: seat-helper-split R2, R14, R30
@test "the device folder tests run after the libudev programs, the process helper tests last" {
  run grep -nE "^  check '(udev tests as display|device folder tests|process helper tests)'" "${audit}"
  [[ "${lines[0]}" == *"check 'udev tests as display'"* ]]
  [[ "${lines[1]}" == *"check 'device folder tests' device_folder_tests" ]]
  [[ "${lines[2]}" == *"check 'process helper tests' process_helper_tests" ]]
}

# Covers: process-identities R18, gui-toolchain R42, two-instances R38
@test "amd64 tools runs sandbox-check's usage tests and the toolchain's tests in an amd64 step" {
  audit_function amd64_tools
  [[ "${status}" -eq 0 ]]
  run steps 'amd64'
  [[ "${output}" == "step amd64 -- bats tests/build/tools.bats tests/build/sandbox_check.bats tests/build/toolchain.bats " ]]
}

# Covers: two-instances R38
@test "the amd64 image is built on the host with the dev image, then its root file system is published for the instance's hash" {
  audit_function build_amd64_image
  [[ "${status}" -eq 0 ]]
  run grep -E '^(build-image|publish)' "${LOG}"
  [[ "${lines[0]}" == "build-image --amd64 --quiet" ]]
  [[ "${lines[1]}" == "publish abcdef012345" ]]
}

# Covers: two-instances R38
@test "a root file system that can't be published fails the amd64 image check" {
  export PUBLISH_FAILS=1
  audit_function build_amd64_image
  [[ "${status}" -eq 1 ]]
}

# Covers: two-instances R38
@test "the amd64 checks run no container of their own: no platform option, no docker" {
  run grep -c -e '--platform' -e 'docker run' "${audit}"
  [[ "${output}" -eq 0 ]]
}

# Covers: process-identities Q1, two-instances R28
@test "mutmut runs on each changed tool module under its full tools. name, in mutmut steps" {
  printf '#!/bin/sh\nprintf "tools/identgen/identities.py\\ntools/pathgen/__init__.py\\n"\n' \
    >"${work}/bin/git"
  audit_function mutation_tests
  [[ "${status}" -eq 0 ]]
  run steps 'mutmut'
  [[ "${lines[0]}" == "step mutmut -- /opt/solibre-python/bin/mutmut run tools.identgen.identities.* tools.pathgen.* " ]]
  [[ "${lines[1]}" == "step mutmut -- /opt/solibre-python/bin/mutmut results " ]]
  [[ "${lines[2]}" == "step mutmut -- /opt/solibre-python/bin/mutmut export-cicd-stats " ]]
  [[ "${lines[3]}" == "step mutmut -- /opt/solibre-python/bin/python -c "* ]]
}

# Covers: two-instances R28
@test "mutmut leaves the checkout's folder alone: its copies are in the work volume's mutants folder, emptied before and after" {
  printf '#!/bin/sh\nprintf "tools/a.py\\n"\n' >"${work}/bin/git"
  audit_function mutation_tests
  [[ "${status}" -eq 0 ]]
  run grep -nE '^(empty mutants|step mutmut)' "${LOG}"
  [[ "${lines[0]}" == *"empty mutants" ]]
  [[ "${lines[-1]}" == *"empty mutants" ]]
  [[ ! -e "${work}/repo/mutants" ]]
}

# Covers: shared-store R9, two-instances R28
@test "the mutation tests empty their copies once they have scored them, or failed" {
  printf '#!/bin/sh\nprintf "tools/a.py\\n"\n' >"${work}/bin/git"
  export MUTMUT_FAILS=1
  audit_function mutation_tests
  [[ "${status}" -ne 0 ]]
  [[ "$(tail -n 1 "${LOG}")" == "empty mutants" ]]
}

@test "no changed module is no mutation run" {
  printf '#!/bin/sh\n' >"${work}/bin/git"
  audit_function mutation_tests
  [[ "${status}" -eq 0 ]]
  [[ ! -s "${LOG}" ]]
}

# Covers: console-shell R7, two-instances R20
@test "the pristine check runs vendortree over every source in a vendor step" {
  mkdir -p "${work}/repo/vendor/kernel/org.a" "${work}/repo/vendor/libs/org.b"
  touch "${work}/repo/vendor/kernel/org.a/get.sh" "${work}/repo/vendor/libs/org.b/get.sh"
  audit_function vendor_pristine
  [[ "${status}" -eq 0 ]]
  run steps 'vendor'
  [[ "${output}" == "step vendor -- /opt/solibre-python/bin/python -m tools.vendortree check vendor/kernel/org.a/src vendor/libs/org.b/src " ]]
}

# Covers: console-shell R7
@test "a failing pristine check fails the audit step" {
  export PRISTINE_FAILS=1
  audit_function vendor_pristine
  [[ "${status}" -eq 1 ]]
}

# Covers: console-shell R7
@test "the pristine check runs after the build, before the smoke test" {
  run grep -nE "^  check '(build|vendor sources pristine|smoke test)'" scripts/audit
  [[ "${lines[0]}" == *"check 'build' make build" ]]
  [[ "${lines[1]}" == *"check 'vendor sources pristine' vendor_pristine" ]]
  [[ "${lines[2]}" == *"check 'smoke test'"* ]]
}

# Makes a `make` that prints MAKE_OUT and exits with MAKE_STATUS, and gives the
# scratch repository the rule file the audit reads.
fake_make() {
  cat >"${work}/bin/make" <<'MAKE'
#!/bin/sh
echo "make $*" >>"${LOG}"
printf '%s\n' "${MAKE_OUT:-}"
exit "${MAKE_STATUS:-0}"
MAKE
  chmod +x "${work}/bin/make"
  cp "${BATS_TEST_DIRNAME}/../../scripts/check-lines.sh" "${work}/repo/scripts/"
}

# Covers: console-shell R13
@test "the no-change build passes when the second build runs no step" {
  fake_make
  MAKE_OUT="make: Nothing to be done for 'all'." audit_function no_change_build
  [[ "${status}" -eq 0 ]]
  run grep '^make ' "${LOG}"
  [[ "${output}" == "make build" ]]
}

# Covers: console-shell R13
@test "the no-change build fails when the second build runs a step of a component" {
  fake_make
  for step in "cp build/obj/bash/bash b.new" "mkfs.erofs --quiet a b" \
    "x86_64-linux-gnu-gcc -c -o a.o a.c"; do
    MAKE_OUT="${step}" audit_function no_change_build
    [[ "${status}" -eq 1 ]]
    [[ "${output}" == *"${step}"* ]]
  done
}

# Covers: console-shell R13
@test "the no-change build fails when the second build fails" {
  fake_make
  MAKE_STATUS=2 audit_function no_change_build
  [[ "${status}" -eq 2 ]]
}

# Covers: console-shell R13
@test "the no-change build runs after the pristine check, before the smoke test" {
  run grep -nE "^  check '(vendor sources pristine|no-change build|smoke test)'" scripts/audit
  [[ "${lines[1]}" == *"check 'no-change build' no_change_build" ]]
  [[ "${lines[0]}" == *"vendor sources pristine"* ]]
  [[ "${lines[2]}" == *"smoke test"* ]]
}

# Covers: parallel-checkouts R25
@test "JOBS reaches the build's make through the environment" {
  # shellcheck disable=SC2016 # The fake make expands these when it runs.
  printf '#!/bin/sh\necho "make $* JOBS=${JOBS-unset}" >>"${LOG}"\n' \
    >"${work}/bin/make"
  export JOBS=4

  audit_function build_outputs

  [[ "${status}" -eq 0 ]]
  run grep '^make build' "${LOG}"
  [[ "${output}" == "make build JOBS=4" ]]
}

# A line's date and time, as `date '+%F %T'` prints them.
readonly STAMP='\[[0-9]{4}-[0-9]{2}-[0-9]{2} [0-9]{2}:[0-9]{2}:[0-9]{2}\]'

@test "an audit check prints its start, then ok with its seconds, then its results" {
  # shellcheck disable=SC2016 # The check's shell expands it.
  audit_function check 'C complexity' sh -c 'echo "a result" >>"$0"' \
    "${results}"

  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" =~ ^${STAMP}\ start:\ C\ complexity$ ]]
  [[ "${lines[1]}" =~ ^${STAMP}\ ok:\ C\ complexity\ \([0-9]+\ s\)$ ]]
  [[ "${lines[2]}" == '  a result' ]]
}

@test "a failed audit check ends with its seconds, then its output" {
  audit_function check 'C complexity' sh -c 'echo why; exit 1'

  [[ "${lines[1]}" =~ ^${STAMP}\ ==\>\ C\ complexity\ failed\ \([0-9]+\ s\):$ ]]
  [[ "${lines[2]}" == why ]]
}

# Covers: two-instances R5
@test "the plain checks run as plain steps: the scans for secrets, duplication, complexity and dead code, and the make targets" {
  audit_function dev gitleaks git --redact --no-banner .
  [[ "${status}" -eq 0 ]]
  run steps 'plain'
  [[ "${output}" == "step plain -- gitleaks git --redact --no-banner . " ]]
  : >"${LOG}"
  audit_function make_targets
  [[ "${status}" -eq 0 ]]
  [[ "$(steps 'plain -- make --dry-run --always-make (all|check|docs|clean) ' | wc -l)" -eq 4 ]]
}

@test "each program's mutation run prints its start and its end" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b src/b.c'
  export FAILING_PROGRAM=core/test_a
  audit_function c_mutation_tests every_program

  [[ "${status}" -eq 1 ]]
  grep -Eq "^${STAMP} start: mutating core/test_a$" <<<"${output}"
  grep -Eq "^${STAMP} ==> mutating core/test_a failed \([0-9]+ s\)$" \
    <<<"${output}"
  grep -Eq "^${STAMP} ok: mutating core/test_b \([0-9]+ s\)$" <<<"${output}"
}

@test "each coverage job prints its start and end with its file and shard" {
  audit_function shell_coverage

  [[ "${status}" -eq 0 ]]
  grep -Eq "^${STAMP} start: tests/scripts/a.bats 1/1$" <<<"${output}"
  grep -Eq "^${STAMP} ok: tests/scripts/a.bats 1/1 \([0-9]+ s\)$" \
    <<<"${output}"
}

# Covers: dev-image-scan R1, vendor-sbom R4
@test "the audit runs no vulnerability check, which scripts/scan-dev-image runs on request" {
  run sed -n '/^audit_checks() {/,/^}/p' "${audit}"
  [[ "${output}" == *"check 'gate"* || "${output}" == *"gate_step"* ]]
  [[ "${output}" != *"vulnerabilit"* ]]
  [[ "${output}" != *"grype"* && "${output}" != *"trivy"* ]]
}

@test "the audit ends with its slowest steps" {
  # shellcheck disable=SC2016 # The script's own text.
  run grep -A1 '^  "${checks}"' "${audit}"
  [[ "${lines[1]}" == '  step::print_slowest' ]]
}

# Runs a script that sources the audit and the fake library, starts a run,
# makes what only the audit makes, changes the file the disk manifest check
# changes, and ends as the argument says.
run_started() {
  mkdir -p "${work}/repo/config"
  printf 'original\n' >"${work}/repo/config/paths.kdl"
  cat >"${work}/started.bash" <<SCRIPT
cd "${work}/repo" && PATH="${work}/bin:\$PATH" && source "${audit}" \
  && source "${work}/fake.bash"
start_run run --audit
printf '%s' "\${CLEANUP_DIR}" >"${work}/dir"
mkdir -p build/coverage/shell-parts
: >"\${CLEANUP_DIR}/a-temporary-file"
cp config/paths.kdl "\${PATHS_BACKUP}"
printf 'changed\n' >config/paths.kdl
$1
SCRIPT
  run bash "${work}/started.bash"
}

# Covers: shared-store R4, R5, R6, R9
@test "a run of the audit leaves nothing and restores the paths file, after a success or a failure" {
  local ending
  for ending in 0 3; do
    run_started "exit ${ending}"
    [[ "${status}" -eq "${ending}" ]]
    [[ ! -e "$(cat "${work}/dir")" ]]
    [[ ! -e "${work}/repo/build/coverage/shell-parts" ]]
    [[ "$(cat "${work}/repo/config/paths.kdl")" == original ]]
  done
}

# Covers: shared-store R4, R5, R6, R9
@test "INT and TERM end a run of the audit with 130 and 143, leaving nothing and the paths file restored" {
  local signal
  for signal in INT:130 TERM:143; do
    run_started "kill -${signal%:*} \$\$; sleep 5"
    [[ "${status}" -eq "${signal#*:}" ]]
    [[ ! -e "$(cat "${work}/dir")" ]]
    [[ ! -e "${work}/repo/build/coverage/shell-parts" ]]
    [[ "$(cat "${work}/repo/config/paths.kdl")" == original ]]
  done
}

# Covers: two-instances R26
@test "a run of the audit opens its run with the audit's folders, once, after the floor" {
  run_started 'exit 0'
  [[ "${status}" -eq 0 ]]
  [[ "$(cat "${LOG}")" == "floor
open run --audit" ]]
}

# Covers: two-instances R26
@test "a command of scan-dev-image opens a command, not a run" {
  mkdir -p "${work}/repo/config"
  # A script file, not `bash -c`: under kcov `set -u` fails the `source` there.
  printf '%s\n' "cd '${work}/repo' && PATH='${work}/bin':\$PATH && source '${audit}' && source '${work}/fake.bash' && start_run command" \
    >"${work}/start-run.sh"
  run bash "${work}/start-run.sh"
  [[ "${status}" -eq 0 ]]
  [[ "$(cat "${LOG}")" == "floor
open command" ]]
}

# Covers: shared-store R1
@test "a run of the audit starts with the floor, then the instance, once" {
  run sed -n '/^start_run() {/,/^}/p' "${audit}"
  [[ "${output}" == *$'\n  disk_floor || exit\n  instance::open "$@" || exit\n'* ]]
  run grep -c 'start_run run --audit' "${audit}"
  [[ "${output}" -eq 1 ]]
}

# Covers: shared-store R34
@test "the C mutation tests end by trimming the store, in a store step" {
  export LISTING='core/test_a src/a.c'
  audit_function c_mutation_tests every_program
  [[ "${status}" -eq 0 ]]
  run steps 'store'
  [[ "${#lines[@]}" -eq 1 ]]
  [[ "${lines[0]}" == "step store -- /opt/solibre-python/bin/python -m tools.store --store /store trim " ]]
  [[ "$(grep -n 'step scorer' "${LOG}" | tail -n1 | cut -d: -f1)" -lt "$(grep -n 'tools.store' "${LOG}" | tail -n1 | cut -d: -f1)" ]]
}

# Covers: shared-store R34
@test "the C mutation tests trim the store when they fail, and still fail" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b src/b.c' FAILING_PROGRAM=core/test_a
  audit_function c_mutation_tests every_program
  [[ "${status}" -eq 1 ]]
  run steps 'store'
  [[ "${#lines[@]}" -eq 1 ]]
}

# Covers: shared-store R34
@test "the C mutation tests trim the store even when the listing fails" {
  export LIST_FAILS=1
  audit_function c_mutation_tests every_program
  [[ "${status}" -eq 1 ]]
  run steps 'store'
  [[ "${#lines[@]}" -eq 1 ]]
}

# Covers: two-instances R47
@test "MUTATION_PROGRAMS limits the C mutation tests to the programs it names, in the listing's order" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b src/b.c\ncore/test_c src/c.c'
  export MUTATION_PROGRAMS='core/test_c core/test_a'

  audit_function c_mutation_tests every_program

  [[ "${status}" -eq 0 ]]
  [[ "$(<"${results}")" == "result for core/test_a
result for core/test_c
built 2 of 2 programs, the rest unchanged since they were built
inputs unknown for 0 of 2 programs
reused 0 of 2 programs, unchanged since they passed" ]]
}

# Covers: two-instances R47
@test "MUTATION_PROGRAMS naming no program of the listing fails and says so" {
  export LISTING='core/test_a src/a.c'
  export MUTATION_PROGRAMS='core/test_nope'

  audit_function c_mutation_tests every_program

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == "no C test program has a source to mutate" ]]
}

# Covers: two-instances R47
@test "the list check still covers every source when MUTATION_PROGRAMS limits the programs" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b src/b.c'
  export MUTATION_PROGRAMS='core/test_a'

  audit_function c_mutation_tests every_program

  run steps 'read-only'
  [[ "${lines[1]}" == *"equivalent-mutants.txt src/a.c src/b.c "* ]]
}

# Covers: shared-store R33
@test "the audit's trim passes SOLIBRE_STORE_CAP_GB on only when it is set" {
  export LISTING='core/test_a src/a.c'
  audit_function c_mutation_tests every_program
  run steps 'store'
  [[ "${lines[0]}" != *SOLIBRE_STORE_CAP_GB* ]]
  : >"${LOG}"
  export SOLIBRE_STORE_CAP_GB=7
  audit_function c_mutation_tests every_program
  run steps 'store'
  [[ "${lines[0]}" == "step store --env SOLIBRE_STORE_CAP_GB=7 -- "* ]]
}

# The audit's scope (mutation-scope): which C test programs `c mutation tests`
# takes up. The fake git answers the base and the changes from BASE, NO_MASTER,
# NO_COMMON, GIT_FAILS, CHANGES and UNTRACKED, and the scope step from
# SCOPE_OUT and SCOPE_FAILS.

# Covers: mutation-scope R1, R10, R11
@test "the audit takes up the programs the tool prints, in the listing's order, and plans and mutates no other" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b src/b.c\ncore/test_c src/c.c'
  export SCOPE_OUT=$'core/test_c\ncore/test_a\n'

  audit_function c_mutation_tests changed_programs

  [[ "${status}" -eq 0 ]]
  [[ "$(<"${results}")" == "result for core/test_a
result for core/test_c
left out 1 of 3 programs, unchanged on this branch
built 2 of 2 programs, the rest unchanged since they were built
inputs unknown for 0 of 2 programs
reused 0 of 2 programs, unchanged since they passed" ]]
  run program_steps
  [[ "${output}" != *core/test_b* ]]
  [[ "${output}" == *core/test_a*core/test_c* ]]
}

# Covers: mutation-scope R2, R4, R5
@test "the scope step gets the changes on stdin and the equivalent-mutant list checkout-relative" {
  export LISTING='core/test_a src/a.c'
  export SCOPE_OUT=$'core/test_a\n'
  export CHANGES='M\0README.md\0D\0src/old.c\0' UNTRACKED='new file.txt\0'

  audit_function c_mutation_tests changed_programs

  [[ "${status}" -eq 0 ]]
  run steps obj
  [[ "${output}" == "step obj --stdin -- env VENV=/opt/solibre-python/bin sh -c "*" sh /os/build/obj/tests/gate --every tests/org.solibre.init/equivalent-mutants.txt " ]]
  [[ "$(tr '\0' '|' <"${LOG}.stdin")" == "M|README.md|D|src/old.c|A|new file.txt|" ]]
}

# Covers: mutation-scope R6
@test "with no master every program is taken up, and the line says so" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b src/b.c'
  export NO_MASTER=1

  audit_function c_mutation_tests changed_programs

  [[ "${status}" -eq 0 ]]
  [[ "$(<"${results}")" == "result for core/test_a
result for core/test_b
no merge base with master: every program taken up
left out 0 of 2 programs, unchanged on this branch
built 2 of 2 programs, the rest unchanged since they were built
inputs unknown for 0 of 2 programs
reused 0 of 2 programs, unchanged since they passed" ]]
  [[ -z "$(steps obj)" ]]
}

# Covers: mutation-scope R6
@test "with no commit in common with master every program is taken up" {
  export LISTING='core/test_a src/a.c'
  export NO_COMMON=1

  audit_function c_mutation_tests changed_programs

  [[ "${status}" -eq 0 ]]
  [[ "$(<"${results}")" == *"no merge base with master: every program taken up
left out 0 of 1 programs"* ]]
}

# Covers: mutation-scope R7
@test "another git failure fails the check with git's message, plans nothing and still trims" {
  export LISTING='core/test_a src/a.c'
  export GIT_FAILS=1

  audit_function c_mutation_tests changed_programs

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"fatal: bad object HEAD"* ]]
  [[ -z "$(steps mutation)" ]]
  [[ "$(steps store | wc -l)" -eq 1 ]]
}

# Covers: mutation-scope R7
@test "a failing scope step fails the check, plans nothing and still trims" {
  export LISTING='core/test_a src/a.c'
  export SCOPE_FAILS=1

  audit_function c_mutation_tests changed_programs

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"scope tool failed"* ]]
  [[ -z "$(steps mutation)" ]]
  [[ "$(steps store | wc -l)" -eq 1 ]]
}

# Covers: mutation-scope R8, R11
@test "MUTATION_PROGRAMS replaces the scope: no scope step, no left out line" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b src/b.c'
  export MUTATION_PROGRAMS='core/test_b'
  export SCOPE_OUT=$'core/test_a\n'

  audit_function c_mutation_tests changed_programs

  [[ "${status}" -eq 0 ]]
  [[ "$(<"${results}")" == "result for core/test_b
built 1 of 1 programs, the rest unchanged since they were built
inputs unknown for 0 of 1 programs
reused 0 of 1 programs, unchanged since they passed" ]]
  [[ -z "$(steps obj)" ]]
}

# Covers: mutation-scope R9
@test "the list check covers every program, the left out ones too, and fails before the scope" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b src/b.c'
  export SCOPE_OUT=$'core/test_a\n' CHECK_FAILS=1

  audit_function c_mutation_tests changed_programs

  [[ "${status}" -eq 1 ]]
  run steps read-only
  [[ "${lines[1]}" == *"equivalent-mutants.txt src/a.c src/b.c "* ]]
  [[ -z "$(steps obj)" ]]
}

# Covers: mutation-scope R9, R12
@test "with no program changed no plan or mutation step runs, the check passes with the zero lines, and the store is trimmed" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b src/b.c'
  export SCOPE_OUT=''
  export CHECK_OUT='unused exclusion: src/z.c:1:1: m'

  audit_function c_mutation_tests changed_programs

  [[ "${status}" -eq 0 ]]
  [[ "$(<"${results}")" == "unused exclusion: src/z.c:1:1: m
left out 2 of 2 programs, unchanged on this branch
built 0 of 0 programs, the rest unchanged since they were built
inputs unknown for 0 of 0 programs
reused 0 of 0 programs, unchanged since they passed" ]]
  [[ -z "$(steps 'mutation|scorer')" ]]
  [[ "$(steps store | wc -l)" -eq 1 ]]
}

# Covers: mutation-scope R12
@test "an empty listing still fails with the old message under the scope" {
  export LISTING='core/test_a -'

  audit_function c_mutation_tests changed_programs

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == "no C test program has a source to mutate" ]]
}

# Covers: mutation-scope R13
@test "every_program keeps every program and prints no scope line" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b src/b.c'

  audit_function c_mutation_tests every_program

  [[ "${status}" -eq 0 ]]
  [[ "$(<"${results}")" != *"left out"* ]]
  [[ "$(<"${results}")" != *"no merge base"* ]]
  [[ -z "$(steps obj)" ]]
}

# Covers: mutation-scope R2
@test "the audit's checks pass changed_programs to the C mutation check" {
  run grep -E "^  check 'c mutation tests'" "${audit}"
  [[ "${output}" == "  check 'c mutation tests' c_mutation_tests changed_programs" ]]
}

# Real git, in a scratch repository, with the audit's functions sourced.
scratch_function() {
  cat >"${work}/scratch.sh" <<'RUN'
cd "$1" && source "$2" && CLEANUP_DIR="$3" && mkdir -p "${CLEANUP_DIR}" \
  && "${@:4}"
RUN
  run bash -c 'bash "$@" | tr "\0" "\n"; exit "${PIPESTATUS[0]}"' _ "${work}/scratch.sh" \
    "${work}/scratch" "${audit}" "${work}/scratch-cleanup" "$@"
}

# Makes the scratch repository: master with a, c and "with space" and the
# mutation steps file, and a branch of it checked out.
scratch_repo() {
  local repo="${work}/scratch"
  mkdir -p "${repo}/scripts"
  git -C "${repo}" init -q -b master
  git -C "${repo}" config user.email t@example.org
  git -C "${repo}" config user.name t
  git -C "${repo}" config commit.gpgsign false
  echo a >"${repo}/a.txt"
  echo c >"${repo}/c.txt"
  echo s >"${repo}/with space.txt"
  printf '# a comment\nreadonly MULL_TIMEOUT_MS=1\n' >"${repo}/scripts/mutation-steps.sh"
  git -C "${repo}" add -A
  git -C "${repo}" commit -q -m base
  git -C "${repo}" checkout -q -b feature
}

# Prints the changes as `<status> <path>` lines, sorted.
changes_lines() {
  paste -d' ' - - <<<"${output}" | sort
}

# Covers: mutation-scope R2
@test "the branch changes: commits since the base, staged, unstaged and new files, a rename as D and A, a space intact" {
  scratch_repo
  local repo="${work}/scratch"
  echo b >"${repo}/b.txt"
  git -C "${repo}" add b.txt
  git -C "${repo}" mv "with space.txt" "moved space.txt"
  git -C "${repo}" rm -q c.txt
  git -C "${repo}" commit -q -m branch
  echo more >>"${repo}/a.txt"
  echo staged >"${repo}/s.txt"
  git -C "${repo}" add s.txt
  echo new >"${repo}/u.txt"

  scratch_function branch_changes "$(git -C "${repo}" merge-base HEAD master)"

  [[ "${status}" -eq 0 ]]
  [[ "$(changes_lines)" == "A b.txt
A moved space.txt
A s.txt
A u.txt
D c.txt
D with space.txt
M a.txt" ]]
}

# Covers: mutation-scope R4
@test "a comment or blank line change to the mutation steps file is dropped, a code change kept" {
  scratch_repo
  local repo="${work}/scratch"
  printf '# a changed comment\n\nreadonly MULL_TIMEOUT_MS=1\n' >"${repo}/scripts/mutation-steps.sh"
  scratch_function branch_changes master
  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]

  printf '# a comment\nreadonly MULL_TIMEOUT_MS=2\n' >"${repo}/scripts/mutation-steps.sh"
  scratch_function branch_changes master
  [[ "$(changes_lines)" == "M scripts/mutation-steps.sh" ]]
}

# Covers: mutation-scope R6
@test "the base is the merge base with master, HEAD on master, and none without master" {
  scratch_repo
  local repo="${work}/scratch" base
  base="$(git -C "${repo}" rev-parse HEAD)"
  echo x >"${repo}/x.txt"
  git -C "${repo}" add x.txt
  git -C "${repo}" commit -q -m more
  scratch_function scope_base
  [[ "${output}" == "${base}" ]]

  git -C "${repo}" checkout -q master
  scratch_function scope_base
  [[ "${output}" == "${base}" ]]

  git -C "${repo}" branch -q -m master other
  scratch_function scope_base
  [[ "${status}" -eq 3 ]]
}
