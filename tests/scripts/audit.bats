# Covers: test-scaffolding R14, R15, R16, R17, R18, R20, R28, R32;
# gate-speed R13, R14, R15
#
# The audit's functions run against a fake `docker` and a fake `git`. The
# fake docker logs each command line, and answers from the variables a case
# sets: LISTING and LIST_FAILS for the program listing, CHECK_FAILS and
# CHECK_OUT for the list check, FAILING_PROGRAM for one program's container.
# The fake git lists the bats files in BATS_FILES, one a line, or a.bats.

# Each case exports its variables for the fake docker the audit function runs.
# shellcheck disable=SC2030,SC2031
setup() {
  work="$(mktemp -d)"
  mkdir -p "${work}/bin" "${work}/repo/scripts"
  cp "${BATS_TEST_DIRNAME}/../../scripts/checkout-id.sh" \
    "${BATS_TEST_DIRNAME}/../../scripts/checkout-suffix.sh" \
    "${BATS_TEST_DIRNAME}/../../scripts/gate-folder.sh" "${work}/repo/scripts/"
  # A linked worktree, so every name carries the suffix.
  printf 'gitdir: elsewhere\n' >"${work}/repo/.git"
  suffix="$(sh "${work}/repo/scripts/checkout-suffix.sh" "${work}/repo")"
  cat >"${work}/bin/docker" <<'DOCKER'
#!/bin/sh
# A call's lines go to the log together: programs run at once, and a long
# argument is written in several pieces.
until mkdir "${DOCKER_LOG}.lock" 2>/dev/null; do :; done
echo "$*" >>"${DOCKER_LOG}"
rmdir "${DOCKER_LOG}.lock"
case "$*" in
  info*) printf '%s\n' "${NCPU:-8}" ;;
  *_print-test-programs*)
    [ -z "${LIST_FAILS:-}" ] || exit 1
    printf '%s\n' "${LISTING:-}" ;;
  *check-list*)
    [ -z "${CHECK_FAILS:-}" ] || exit 1
    printf '%s' "${CHECK_OUT:-}" ;;
  *mull-runner*)
    # Records when each program's run starts and ends, around a pause.
    program="$(echo "$*" | tr '\n' ' ' | sed 's/.* sh \([^ ]*\) .*/\1/')"
    echo "start ${program}" >>"${MULL_RUNS:-/dev/null}"
    [ -z "${MULL_PAUSE:-}" ] || sleep "${MULL_PAUSE}"
    echo "end ${program}" >>"${MULL_RUNS:-/dev/null}"
    case "$*" in *" ${FAILING_PROGRAM:-no-program} "*) exit 1 ;; esac
    case "$*" in
      *" ${UNCHANGED_PROGRAM:-no-program} "*)
        printf 'unchanged\n%s: 100.0%% of 3 mutants\nsrc/x.c:1:1: m\n' \
          "${UNCHANGED_PROGRAM}" ;;
      *) echo "key the-key" ;;
    esac ;;
  *"mull_score.py score"*)
    printf 'result for %s\n' "$(echo "$*" | tr '\n' ' ' | sed 's/.* sh \([^ ]*\) .*/\1/')" ;;
  *"mutmut run"*) [ -z "${MUTMUT_FAILS:-}" ] || exit 1 ;;
  *kcov*) [ -z "${KCOV_FAILS:-}" ] || exit 1 ;;
  *_udev-imports*) [ -z "${UDEV_IMPORTS_FAIL:-}" ] || exit 1 ;;
  *_lint-gui-check*) [ -z "${CXX_EDGES_FAIL:-}" ] || exit 1 ;;
  *_fuzz*) [ -z "${FUZZ_FAILS:-}" ] || exit 1 ;;
  *-imports*) [ -z "${HELPER_IMPORTS_FAIL:-}" ] || exit 1 ;;
  *setpriv*) [ -z "${HELPER_PROCESS_FAILS:-}" ] || exit 1 ;;
  *process-helper-process/*) [ -z "${PROCESS_HELPER_FAILS:-}" ] || exit 1 ;;
  *device-helper-folder/*) [ -z "${DEVICE_FOLDER_FAILS:-}" ] || exit 1 ;;
  *--user*) [ -z "${DISPLAY_FAILS:-}" ] || exit 1 ;;
  *coverage_summary*) echo "shell coverage: 90.0% of 10 lines" ;;
esac
DOCKER
  cat >"${work}/bin/git" <<'GIT'
#!/bin/sh
case "$*" in
  'rev-parse HEAD^{tree}') printf '%s\n' "${HEAD_TREE:-the-tree}" ;;
  'status --porcelain') printf '%s' "${PORCELAIN:-}" ;;
  *) printf '%s\n' "${BATS_FILES:-tests/scripts/a.bats}" ;;
esac
GIT
  cat >"${work}/bin/make" <<'MAKE'
#!/bin/sh
echo "make $*" >>"${DOCKER_LOG}"
MAKE
  chmod +x "${work}/bin/docker" "${work}/bin/git" "${work}/bin/make"
  export DOCKER_LOG="${work}/docker.log"
  export CALLS="${work}/calls"
  : >"${DOCKER_LOG}"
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
cd "$1" && PATH="$2/bin:$PATH" && source "$4" && set_names && RESULTS="$3" \
  && IMAGE=the-dev-image && IMAGE_AMD64=the-amd64-image \
  && image_builder() { echo "build-image $*" >>"${DOCKER_LOG}"; } \
  && CLEANUP_DIR="$2/cleanup" && mkdir -p "${CLEANUP_DIR}" \
  && fill_vendor() { [ -z "${FILL_FAILS:-}" ] || return 1; echo "fill-vendor $*" >>"${DOCKER_LOG}"; } && "${@:5}"
RUN
}

@test "the coverage run sets TEST_SHELL=bash and counts only scripts/" {
  audit_function shell_coverage
  [[ "${status}" -eq 0 ]]
  run grep ' kcov --include-path' "${DOCKER_LOG}"
  [[ "${output}" == *"--network none"* ]]
  [[ "${output}" == *"env TEST_SHELL=bash kcov --include-path=/os/scripts "* ]]
  [[ "${output}" == *"build/coverage/shell-parts/a-1 bats tests/scripts/a.bats" ]]
}

# Covers: gate-speed R13
@test "each bats file runs under kcov in a container of its own, whole" {
  export BATS_FILES=$'tests/scripts/a.bats\ntests/scripts/b.bats'
  audit_function shell_coverage
  [[ "${status}" -eq 0 ]]
  run grep -c ' kcov --include-path' "${DOCKER_LOG}"
  [[ "${output}" -eq 2 ]]
  run grep -F -- '-e BATS_SHARD=1/1 ' "${DOCKER_LOG}"
  [[ "${output}" == *"shell-parts/a-1 bats tests/scripts/a.bats"* ]]
  [[ "${output}" == *"shell-parts/b-1 bats tests/scripts/b.bats"* ]]
}

# Covers: gate-speed R15
@test "each coverage container is named after the check, its file and its shard" {
  audit_function check 'shell coverage' shell_coverage
  run grep ' kcov --include-path' "${DOCKER_LOG}"
  [[ "${output}" =~ --name\ myfoss-os-audit-shell-coverage-a-1of1-p[0-9]+${suffix}\  ]]
}

# Covers: gate-speed R15
@test "a check's containers are named after it, with the audit's pid and the suffix" {
  audit_function check 'C complexity' dev lizard
  run grep ' lizard' "${DOCKER_LOG}"
  [[ "${output}" =~ ^run\ --rm\ --name\ myfoss-os-audit-c-complexity-p[0-9]+${suffix}\  ]]
}

# Covers: gate-speed R13
@test "the coverage jobs start with the slow files, in the order given, the smoke test in four shards" {
  audit_fields coverage_jobs tests/scripts/a.bats \
    tests/scripts/make_noop_build.bats tests/scripts/smoke_test.bats
  [[ "${status}" -eq 0 ]]
  # Each job's fourth field, its container's name, holds the run's pid.
  local name="myfoss-os-audit" pid="-p[0-9]*${suffix}"
  [[ "${output}" == $(printf '%s|' \
    1/1 build/coverage/shell-parts/make_noop_build-1 \
    tests/scripts/make_noop_build.bats "${name}-make_noop_build-1of1${pid}" \
    1/4 build/coverage/shell-parts/smoke_test-1 tests/scripts/smoke_test.bats \
    "${name}-smoke_test-1of4${pid}" \
    2/4 build/coverage/shell-parts/smoke_test-2 tests/scripts/smoke_test.bats \
    "${name}-smoke_test-2of4${pid}" \
    3/4 build/coverage/shell-parts/smoke_test-3 tests/scripts/smoke_test.bats \
    "${name}-smoke_test-3of4${pid}" \
    4/4 build/coverage/shell-parts/smoke_test-4 tests/scripts/smoke_test.bats \
    "${name}-smoke_test-4of4${pid}" \
    1/1 build/coverage/shell-parts/a-1 tests/scripts/a.bats \
    "${name}-a-1of1${pid}") ]]
}

# Covers: gate-speed R13
@test "the parts are merged into the report before the summary" {
  export BATS_FILES=$'tests/scripts/a.bats\ntests/scripts/smoke_test.bats'
  audit_function shell_coverage
  [[ "${status}" -eq 0 ]]
  run grep -n -e 'kcov --merge' -e 'coverage_summary' "${DOCKER_LOG}"
  [[ "${lines[0]}" == *" kcov --merge build/coverage/shell build/coverage/shell-parts/smoke_test-1 build/coverage/shell-parts/smoke_test-2 build/coverage/shell-parts/smoke_test-3 build/coverage/shell-parts/smoke_test-4 build/coverage/shell-parts/a-1" ]]
  [[ "${lines[1]}" == *"coverage_summary.py build/coverage/shell" ]]
}

# Covers: gate-speed R13
@test "the coverage run replaces the old parts" {
  mkdir -p "${work}/repo/build/coverage/shell-parts/gone-1"
  audit_function shell_coverage
  [[ "${status}" -eq 0 ]]
  [[ ! -e "${work}/repo/build/coverage/shell-parts/gone-1" ]]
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

@test "the gate step is skipped when check-all passed this tree and nothing changed" {
  export VIBES_CHECK_ALL_PASSED=the-tree
  audit_function gate_step

  [[ "${status}" -eq 0 ]]
  [[ "${output}" =~ ^${STAMP}\ ok:\ gate\ \(already\ passed\ on\ this\ tree\)$ ]]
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

@test "a failed listing fails and mutates nothing" {
  export LIST_FAILS=1
  audit_function c_mutation_tests
  [[ "${status}" -eq 1 ]]
  run grep -c mull-runner "${DOCKER_LOG}"
  [[ "${output}" -eq 0 ]]
}

@test "a list with no source to mutate fails and says so" {
  export LISTING=$'core/test_a -\ncore/test_b -'
  audit_function c_mutation_tests
  [[ "${status}" -eq 1 ]]
  [[ "${output}" == "no C test program has a source to mutate" ]]
  run grep -c mull-runner "${DOCKER_LOG}"
  [[ "${output}" -eq 0 ]]
}

@test "a malformed equivalent-mutant list fails before any program runs" {
  export LISTING='core/test_a src/a.c' CHECK_FAILS=1
  audit_function c_mutation_tests
  [[ "${status}" -eq 1 ]]
  run grep -c mull-runner "${DOCKER_LOG}"
  [[ "${output}" -eq 0 ]]
  [[ ! -s "${results}" ]]
}

@test "a failing program fails the check and the others still run" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b src/b.c'
  export FAILING_PROGRAM=core/test_a
  audit_function c_mutation_tests
  [[ "${status}" -eq 1 ]]
  [[ "$(<"${results}")" == "result for core/test_b" ]]
}

@test "two programs are mutated at once, and their results keep the programs' order" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b src/b.c\ncore/test_c src/c.c'
  export MULL_JOBS=2 MULL_PAUSE=0.5 MULL_RUNS="${work}/runs"

  audit_function c_mutation_tests

  [[ "${status}" -eq 0 ]]
  [[ "$(<"${results}")" == "result for core/test_a
result for core/test_b
result for core/test_c" ]]
  # The second program starts before the first ends, and the third waits.
  mapfile -t runs <"${MULL_RUNS}"
  [[ "${runs[0]}" == start* && "${runs[1]}" == start* ]]
  [[ "${runs[2]}" == end* ]]
}

@test "a program that fails among others run at once still fails the step" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b src/b.c\ncore/test_c src/c.c'
  export MULL_JOBS=2 FAILING_PROGRAM=core/test_b

  audit_function c_mutation_tests

  [[ "${status}" -eq 1 ]]
  [[ "$(<"${results}")" == "result for core/test_a
result for core/test_c" ]]
}

@test "every program's lines come first, then the unused exclusions" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b src/b.c'
  export CHECK_OUT='unused exclusion: src/z.c:1:1: m'
  audit_function c_mutation_tests
  [[ "${status}" -eq 0 ]]
  [[ "$(<"${results}")" == "result for core/test_a
result for core/test_b
unused exclusion: src/z.c:1:1: m" ]]
}

@test "a program without a source is not mutated" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b -'
  audit_function c_mutation_tests
  [[ "${status}" -eq 0 ]]
  [[ "$(<"${results}")" == "result for core/test_a" ]]
}

# Covers: gate-speed R12
@test "a program unchanged since it passed keeps its result lines and isn't scored" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b src/b.c'
  export UNCHANGED_PROGRAM=core/test_a
  audit_function c_mutation_tests
  [[ "${status}" -eq 0 ]]
  [[ "$(<"${results}")" == "core/test_a: 100.0% of 3 mutants
src/x.c:1:1: m
result for core/test_b" ]]
  [[ "${output}" == *"not mutating core/test_a: unchanged since it passed"* ]]
  [[ "${output}" == *"mutating core/test_b"* ]]
  run grep -c 'mull_score.py score' "${DOCKER_LOG}"
  [[ "${output}" -eq 1 ]]
}

# Covers: gate-speed R12
@test "the key the program's container printed goes to its scoring" {
  export LISTING='core/test_a src/a.c'
  audit_function c_mutation_tests
  [[ "${status}" -eq 0 ]]
  docker_lines 'mull_score.py score'
  [[ "${#lines[@]}" -eq 1 ]]
  [[ "${lines[0]}" == *" the-key"* ]]
}

# The fake docker logs a multi-line script argument over several lines; this
# prints one line per docker command.
docker_commands() {
  tr '\n' ' ' <"${DOCKER_LOG}" | sed 's/ run --rm / \nrun --rm /g'
}

# Runs the docker commands the case logged, keeping those matching a pattern.
docker_lines() {
  run bash -c "$(declare -f docker_commands); docker_commands | grep -E '$1'"
}

@test "each program's container gets seven arguments and a read-only checkout" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b src/b.c'
  audit_function c_mutation_tests
  [[ "${status}" -eq 0 ]]
  docker_lines ' sh core/test_[ab] src/'
  [[ "${#lines[@]}" -eq 2 ]]
  for line in "${lines[@]}"; do
    [[ "${line}" == *"--network none"* ]]
    [[ "${line}" == *":/os:ro "* ]]
    [[ "${line}" == *" 30000 80 /os/tests/org.solibre.init/"* ]]
    # The fake git's answer stands for the scorer's hash.
    [[ "${line}" =~ equivalent-mutants\.txt\ tests/scripts/a\.bats\ $ ]]
  done
  # Programs run at once (MULL_JOBS), so either may start first.
  [[ "${lines[*]}" == *" sh core/test_a src/a.c clang-18 "* ]]
  [[ "${lines[*]}" == *" sh core/test_b src/b.c clang-18 "* ]]
}

@test "the listing and the list check run read-only, with every source" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b src/b.c'
  audit_function c_mutation_tests
  docker_lines '_print-test-programs|check-list'
  [[ "${#lines[@]}" -eq 2 ]]
  [[ "${lines[0]}" == *"--network none"*":/os:ro "* ]]
  [[ "${lines[1]}" == *"--network none"*":/os:ro "* ]]
  [[ "${lines[1]}" == *"equivalent-mutants.txt src/a.c src/b.c "* ]]
}

# Covers: gui-toolchain Q1
@test "the read-only containers drop every capability but the nine they need" {
  export LISTING=$'core/test_a src/a.c'
  audit_function c_mutation_tests
  docker_lines ' sh core/test_a |_print-test-programs|check-list'
  [[ "${#lines[@]}" -eq 4 ]]
  for line in "${lines[@]}"; do
    [[ "${line}" == *"--cap-drop ALL "* ]]
    [[ "${line}" == *"--security-opt no-new-privileges "* ]]
    added="$(grep -o -- '--cap-add [A-Z_]*' <<<"${line}" | sort | tr '\n' ' ')"
    [[ "${added}" == "--cap-add CHOWN --cap-add DAC_OVERRIDE --cap-add FOWNER --cap-add KILL --cap-add MKNOD --cap-add NET_ADMIN --cap-add SETGID --cap-add SETPCAP --cap-add SETUID " ]]
  done
}

# Covers: gui-toolchain Q1, R46
@test "a C++ program is built with the C++ compiler of Mull's plugin" {
  export LISTING=$'core/test_a src/a.c\nudev-core/test_b src/b.cc'
  audit_function c_mutation_tests
  [[ "${status}" -eq 0 ]]
  docker_lines ' sh (core|udev-core)/test_[ab] src/'
  [[ "${#lines[@]}" -eq 2 ]]
  # Programs run at once (MULL_JOBS), so either may start first.
  [[ "${lines[*]}" == *" sh core/test_a src/a.c clang-18 -fpass-plugin="* ]]
  [[ "${lines[*]}" == *" sh udev-core/test_b src/b.cc clang++-18 -fpass-plugin="* ]]
}

# Covers: gui-toolchain Q1, R46
@test "only each program's container gets the vendor folders, read-only" {
  vendor_packages
  export LISTING=$'udev-core/test_a src/a.cc'
  audit_function c_mutation_tests
  docker_lines ' sh udev-core/test_a '
  [[ "${output}" == *"$(mount_of kernel/org.a) "* ]]
  # Covers: gate-speed R15
  [[ "${output}" =~ --name\ myfoss-os-audit-udev-core-test_a-p[0-9]+${suffix}\  ]]
  [[ "${output}" == *"$(mount_of libs/org.b) "* ]]
  docker_lines '_print-test-programs|check-list'
  [[ "${output}" != *"myfoss-os-vendor"* ]]
}

@test "the coverage run keeps its default capabilities" {
  audit_function shell_coverage
  docker_lines 'kcov'
  [[ "${output}" != *"--cap-drop"* ]]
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
  [[ "${output}" == *$'\nfiles-core/test_browser src/org.solibre.files/core/browser.cc\n'* ]]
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

@test "only each program's container gets the build volume" {
  export LISTING=$'core/test_a src/a.c'
  audit_function c_mutation_tests
  docker_lines ' sh core/test_a '
  [[ "${output}" == *"-v myfoss-os-build-obj${suffix}:/os/build/obj "* ]]
  docker_lines '_print-test-programs|check-list'
  [[ "${output}" != *"myfoss-os-build-obj"* ]]
}

# Covers: shared-store R28
@test "a mutation container mounts the store and the run's report volume" {
  export LISTING=$'core/test_a src/a.c'
  audit_function c_mutation_tests
  docker_lines ' sh core/test_a '
  [[ "${output}" == *"-v myfoss-os-store:/store "* ]]
  [[ "${output}" != *"myfoss-os-store:/store:ro"* ]]
}

# Covers: shared-store R25, R28
@test "the containers that run the gate's programs mount the store read-only" {
  display_repo
  export LISTING=$'udev-core/test_x src/a.c'
  audit_function udev_tests_as_display
  docker_lines '[-]-user'
  [[ "${output}" == *"-v myfoss-os-store:/store:ro "* ]]
}

@test "the volume's mount point is made in the checkout before a program runs" {
  export LISTING=$'core/test_a src/a.c'
  audit_function c_mutation_tests
  [[ -d "${work}/repo/build/obj" ]]
}

# Runs the script that builds and mutates one program, then, unless it said
# the program is unchanged since it passed, the one that scores it, with
# fakes for make, git, mull-runner and the Python that scores, which log
# their arguments to $CALLS. The fake git answers `diff` with $DIFF, which the
# key must ignore. The built program, its test data, the equivalent-mutant
# list and the scorer's hash hold $PROGRAM, $DATA, $LIST and $SCORER, and the
# fake scorer prints a score's line and the mutants that survived, and fails
# when $SCORE_FAILS is set.
mull_program() {
  local obj=/os/build/obj/tests/mull out
  mkdir -p "${work}/venv" "$(dirname "${obj}/$1")"
  export FAKE_STORE="${work}/store"
  printf '%s' "${PROGRAM:-program}" >"${obj}/$1"
  printf '%s' "${DATA:-data}" >"${obj}/test-data.sum"
  printf '%s' "${LIST:-}" >"${work}/repo/list.txt"
  printf '%s\n' "${MULL_YML:-excludePaths: [tests]}" >"${work}/repo/mull.yml"
  for tool in make mull-runner git; do
    # shellcheck disable=SC2016 # The fake's shell expands these.
    printf '#!/bin/sh\necho "%s $*" >>"${CALLS}"\n[ "$1" != diff ] || echo "${DIFF:-}"\n[ "$1" != --version ] || echo "${RUNNER_VERSION:-}"\n[ "$1" != -C ] || find /os/build/obj/tests/mull -name "*.gcda" >>"${CALLS}" 2>/dev/null || true\n[ "$1" != -C ] || sed "s/^/config: /" "${MULL_CONFIG}" >>"${CALLS}"\n' \
      "${tool}" >"${work}/bin/${tool}"
    chmod +x "${work}/bin/${tool}"
  done
  # shellcheck disable=SC2016 # The fake's shell expands these.
  printf '#!/bin/sh\ncase "$*" in\n  *"records file"*) f="${FAKE_STORE}/$7/$8"; [ ! -f "${f}" ] || echo "${f}"; exit 0 ;;\n  *"records pass"*) mkdir -p "${FAKE_STORE}/$8"; cp "${10}" "${FAKE_STORE}/$8/"; exit 0 ;;\nesac\necho "score $*" >>"${CALLS}"\necho "%s: 90.0%% of 10 mutants"\necho "src/a.c:1:1: cxx_add_to_sub"\n[ -z "${SCORE_FAILS:-}" ]\n' \
    "$1" >"${work}/venv/python"
  chmod +x "${work}/venv/python"
  # shellcheck disable=SC1090
  (
    cd "${work}/repo" && source "${audit}" \
      && out="$(env PATH="${work}/bin:${PATH}" VENV="${work}/venv" \
        sh -c "${MULL_PROGRAM}" sh "$1" "${3:-src/a.c}" "${2:-clang-18}" 10000 80 \
        list.txt "${SCORER:-scorer}")" \
      && printf '%s\n' "${out}" \
      && if [[ "${out}" != unchanged$'\n'* ]]; then
        env PATH="${work}/bin:${PATH}" VENV="${work}/venv" \
          sh -c "${MULL_SCORE}" sh "$1" list.txt 80 "${3:-src/a.c}" \
          "${out#key }"
      fi
  )
}

@test "a program builds into the shared Mull folder, its report apart" {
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

# Covers: scene-workers Q1
# Covers: gate-speed R14
@test "a Mull runner's container has a process limit and at most four processors" {
  export LISTING=$'core/test_a src/a.c'
  audit_function c_mutation_tests
  [[ "${status}" -eq 0 ]]
  run grep -e '--pids-limit' "${DOCKER_LOG}"
  [[ "${output}" == *" --pids-limit 4096 --cpus 4 "* ]]
  # Only the runner's container is limited, not the scoring.
  [[ "$(grep -c -e '--pids-limit' "${DOCKER_LOG}")" -eq 1 ]]
}

@test "a Mull runner gets no more processors than the engine has" {
  export LISTING=$'core/test_a src/a.c'
  export NCPU=2
  audit_function c_mutation_tests
  run grep -e '--pids-limit' "${DOCKER_LOG}"
  [[ "${output}" == *" --cpus 2 "* ]]
}

@test "the runner is the container's first process, so no mutant can end it" {
  # A mutant of the helper's sweep ends every process it can reach in the
  # container; the first process of a container ignores a signal from inside.
  # shellcheck disable=SC1090
  source "${audit}"
  [[ "${MULL_PROGRAM}" == *$'\n  exec mull-runner '* ]]
  [[ "${MULL_PROGRAM}" != *"mull_score.py"* ]]
  [[ "${MULL_SCORE}" == *"mull_score.py score"* ]]
}

# Covers: process-identities Q1
@test "stale counter files are pruned before the build, other objects kept" {
  local obj=/os/build/obj/tests/mull
  mkdir -p "${obj}/core"
  touch "${obj}/core/stale.gcda" "${obj}/core/keep.o"

  run mull_program core/test_a

  [[ "${status}" -eq 0 ]]
  [[ -e "${obj}/core/keep.o" ]]
  [[ ! -e "${obj}/core/stale.gcda" ]]
  [[ "$(grep -c gcda "${CALLS}")" -eq 0 ]]
  rm -rf "${obj}"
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

# Covers: gate-speed R12
@test "each thing a program's score depends on mutates it again" {
  local change
  for change in PROGRAM=other DATA=other LIST=other SCORER=other \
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

# Makes two vendor packages in the scratch repository.
vendor_packages() {
  mkdir -p "${work}/repo/vendor/kernel/org.a" "${work}/repo/vendor/libs/org.b"
  cp "${BATS_TEST_DIRNAME}/../../scripts/vendor-folders.sh" "${work}/repo/scripts/"
  printf 'VERSION=1\n' | tee "${work}/repo/vendor/kernel/org.a/get.sh" \
    >"${work}/repo/vendor/libs/org.b/get.sh"
}

# Prints the vendor folder of a package of the scratch repository, given its
# folder below vendor/.
folder_of() {
  printf '%s@1-%s' "${1##*/}" "$(printf 'VERSION=1\n' | sha256sum | cut -c1-12)"
}

# Prints the read-only Subpath mount of that folder, as the audit passes it.
mount_of() {
  printf 'type=volume,src=myfoss-os-store,dst=/os/vendor/%s/src,volume-subpath=vendor/%s,readonly' \
    "$1" "$(folder_of "$1")"
}

# Covers: console-shell R8
@test "vendor_mounts prints a read-only mount for each get.sh" {
  vendor_packages
  audit_function vendor_mounts
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "--mount"$'\n'"$(mount_of kernel/org.a)"$'\n--mount\n'"$(mount_of libs/org.b)" ]]
}

# Covers: shared-store R47
@test "the audit fills the vendor folders once, before its first container that mounts them" {
  vendor_packages
  audit_function build_outputs
  [[ "${status}" -eq 0 ]]
  grep -qx "fill-vendor the-dev-image vendor/kernel/org.a $(folder_of kernel/org.a) vendor/libs/org.b $(folder_of libs/org.b)" "${DOCKER_LOG}"
  [[ "$(grep -c '^fill-vendor' "${DOCKER_LOG}")" -eq 1 ]]
  [[ "$(grep -n '^fill-vendor' "${DOCKER_LOG}" | cut -d: -f1)" -lt "$(grep -n 'bats tests/build' "${DOCKER_LOG}" | cut -d: -f1)" ]]
}

# Covers: shared-store R47
@test "the audit's offline container with the build volume fills the folders too" {
  vendor_packages
  audit_function dev_offline --obj-volume true
  [[ "${status}" -eq 0 ]]
  [[ "$(grep -c '^fill-vendor' "${DOCKER_LOG}")" -eq 1 ]]
  run grep 'the-dev-image' "${DOCKER_LOG}"
  [[ "${output}" == *"$(mount_of kernel/org.a)"* ]]
}

# Covers: shared-store R47
@test "an audit step that mounts no vendor folder fills nothing" {
  vendor_packages
  audit_function dev true
  [[ "${status}" -eq 0 ]]
  audit_function dev_offline true
  [[ "${status}" -eq 0 ]]
  run grep -c '^fill-vendor' "${DOCKER_LOG}"
  [[ "${output}" -eq 0 ]]
}

# Covers: shared-store R47
@test "a fill that fails stops the step before its container" {
  vendor_packages
  export FILL_FAILS=1
  audit_function build_outputs
  [[ "${status}" -ne 0 ]]
  run grep -c 'bats tests/build' "${DOCKER_LOG}"
  [[ "${output}" -eq 0 ]]
}

# Covers: console-shell R8
@test "the build-output tests get the vendor folders" {
  vendor_packages
  audit_function build_outputs
  [[ "${status}" -eq 0 ]]
  run grep 'bats tests/build' "${DOCKER_LOG}"
  [[ "${output}" == *"$(mount_of kernel/org.a)"* ]]
  [[ "${output}" == *"$(mount_of libs/org.b)"* ]]
  [[ "${output}" == *"-v myfoss-os-build-obj${suffix}:/os/build/obj"* ]]
}

# Covers: gui-toolchain R14
@test "the build-output tests start from a settled build: the digests touched, the build remade, then the tests" {
  vendor_packages
  audit_function build_outputs
  [[ "${status}" -eq 0 ]]
  run grep -nE 'touch|^make build|bats tests/build' "${DOCKER_LOG}"
  [[ "${#lines[@]}" -eq 3 ]]
  [[ "${lines[0]}" == *"-v myfoss-os-build-obj${suffix}:/os/build/obj"*"touch /os/build/obj/digests/"* ]]
  [[ "${lines[1]}" == *"make build" ]]
  [[ "${lines[2]}" == *"bats tests/build" ]]
}

# Covers: gui-toolchain R17
@test "udev imports checks the library the build made, offline with the build and vendor folders" {
  vendor_packages

  audit_function udev_imports

  [[ "${status}" -eq 0 ]]
  run grep -- '_udev-imports' "${DOCKER_LOG}"
  [[ "${#lines[@]}" -eq 1 ]]
  [[ "${output}" == *"--network none"* ]]
  [[ "${output}" == *"-v myfoss-os-build-obj${suffix}:/os/build/obj"* ]]
  [[ "${output}" == *"$(mount_of kernel/org.a)"* ]]
  [[ "${output}" == *" make -s _udev-imports" ]]
}

# Covers: gui-toolchain R17
@test "udev imports fails when the check does" {
  vendor_packages
  export UDEV_IMPORTS_FAIL=1

  audit_function udev_imports

  [[ "${status}" -eq 1 ]]
}

# Covers: gui-toolchain R17
@test "udev imports runs after the build outputs, before the disk manifest" {
  run grep -nE "^  check '(build outputs|udev imports|disk manifest)'" scripts/audit
  [[ "${lines[0]}" == *"check 'build outputs' build_outputs" ]]
  [[ "${lines[1]}" == *"check 'udev imports' udev_imports" ]]
  [[ "${lines[2]}" == *"check 'disk manifest'"* ]]
}

# Covers: gui-toolchain Q1, Q2; display-core Q1, Q6
@test "c++ edges runs the Makefile's lint of the target-library files of gui-check and the display core, offline with the build and vendor folders" {
  vendor_packages

  audit_function cxx_edges

  [[ "${status}" -eq 0 ]]
  run grep -- '_lint-gui-check' "${DOCKER_LOG}"
  [[ "${#lines[@]}" -eq 1 ]]
  [[ "${output}" == *"--network none"* ]]
  [[ "${output}" == *"-v myfoss-os-build-obj${suffix}:/os/build/obj"* ]]
  [[ "${output}" == *"$(mount_of kernel/org.a)"* ]]
  [[ "${output}" == *" make -s _lint-gui-check _lint-display" ]]
}

# Covers: gui-toolchain Q1, Q2
@test "c++ edges fails when a tool does" {
  vendor_packages
  export CXX_EDGES_FAIL=1

  audit_function cxx_edges

  [[ "${status}" -eq 1 ]]
}

# Covers: gui-toolchain Q1, Q2
@test "c++ edges runs after the build outputs and udev imports, before the disk manifest" {
  run grep -nE "^  check '(udev imports|c\+\+ edges|disk manifest)'" scripts/audit
  [[ "${lines[0]}" == *"check 'udev imports' udev_imports" ]]
  [[ "${lines[1]}" == *"check 'c++ edges' cxx_edges" ]]
  [[ "${lines[2]}" == *"check 'disk manifest'"* ]]
}

# Our libudev's test programs, run as the non-root identity: the scratch
# repository holds the identities file the audit reads its ids from.
display_repo() {
  mkdir -p "${work}/repo/config"
  printf 'identity "display" uid=100 gid=101\nidentity "display-worker" uid=102 gid=103\n' \
    >"${work}/repo/config/identities.kdl"
}

# Covers: gui-toolchain Q3, R25
@test "each libudev test program runs as the non-root identity with every capability dropped" {
  display_repo
  export LISTING=$'core/test_a src/a.c\nudev-core/test_x src/x.cc\nudev-sys/test_y -'

  audit_function udev_tests_as_display

  [[ "${status}" -eq 0 ]]
  docker_lines '[-]-user'
  [[ "${#lines[@]}" -eq 1 ]]
  line="${lines[0]}"
  [[ "${line}" == *"--user 100:101 "* ]]
  [[ "${line}" == *"--cap-drop ALL "* ]]
  [[ "${line}" == *"--security-opt no-new-privileges "* ]]
  [[ "${line}" == *"--network none "* ]]
  [[ "${line}" != *"--cap-add"* ]]
  [[ "${line}" == *"-v ${work}/repo:/os:ro "* ]]
  [[ "${line}" == *"-v myfoss-os-build-obj${suffix}:/os/build/obj:ro "* ]]
  [[ "${line}" == *"--tmpfs /tmp"* ]]
  [[ "${line}" == *" /os/build/obj/tests/gate udev-core/test_x udev-sys/test_y "* ]]
  [[ "${line}" != *"core/test_a"* ]]
}

# Covers: gui-toolchain Q3
@test "a linked worktree's gate folder is the one every worktree has, as scripts/check names it" {
  display_repo
  export LISTING=$'udev-core/test_x src/x.cc'

  audit_function udev_tests_as_display

  docker_lines '[-]-user'
  [[ "${lines[0]}" == *" /os/build/obj/tests/gate udev-core/test_x "* ]]
}

# Covers: gui-toolchain Q3
@test "the main checkout's gate folder carries the checkout's id, as scripts/check names it" {
  display_repo
  rm -f "${work}/repo/.git"
  mkdir "${work}/repo/.git"
  export LISTING=$'udev-core/test_x src/x.cc'

  audit_function udev_tests_as_display

  docker_lines '[-]-user'
  scope="$(cd "${work}/repo" && sh scripts/checkout-id.sh)"
  [[ "${lines[0]}" == *" /os/build/obj/tests/gate-${scope} "* ]]
}

# Covers: gui-toolchain Q3
@test "a libudev program that fails fails the check" {
  display_repo
  export LISTING=$'udev-core/test_x src/x.cc' DISPLAY_FAILS=1

  audit_function udev_tests_as_display

  [[ "${status}" -eq 1 ]]
}

# Covers: gui-toolchain Q3
@test "no libudev program to run fails the check and says so" {
  display_repo
  export LISTING=$'core/test_a src/a.c'

  audit_function udev_tests_as_display

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"no libudev test program"* ]]
  docker_lines '[-]-user'
  [[ "${#lines[@]}" -eq 0 ]]
}

# Covers: gui-toolchain Q3
@test "a failed listing fails the check and runs nothing" {
  display_repo
  export LIST_FAILS=1

  audit_function udev_tests_as_display

  [[ "${status}" -eq 1 ]]
  docker_lines '[-]-user'
  [[ "${#lines[@]}" -eq 0 ]]
}

# Runs the script of the container on programs that report what they were
# given, in a folder that stands for the checkout's.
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
@test "the container's script gives each program a scratch folder and a coverage folder of its own, and runs them all" {
  run display_script udev-core/test_bad udev-core/test_ok

  [[ "${status}" -eq 1 ]]
  [[ "$(wc -l <"${work}/ran")" -eq 2 ]]
  [[ "$(sed -n 's/.*\[\(.*\)\] \[\(.*\)\]/\1/p' "${work}/ran" | sort -u | wc -l)" -eq 2 ]]
  [[ "$(sed -n 's/.*\[\(.*\)\] \[\(.*\)\]/\2/p' "${work}/ran" | sort -u | wc -l)" -eq 2 ]]
}

# Covers: gui-toolchain Q3
@test "the container's script passes when every program does" {
  run display_script udev-core/test_ok

  [[ "${status}" -eq 0 ]]
}

# Covers: gui-toolchain Q3
@test "the libudev programs run as the identity after the C mutation tests" {
  run grep -nE "^  check '(c mutation tests|udev tests as display)'" scripts/audit
  [[ "${lines[0]}" == *"check 'c mutation tests' c_mutation_tests" ]]
  [[ "${lines[1]}" == *"check 'udev tests as display' udev_tests_as_display" ]]
}

# The container's script, with a `setpriv` that records its options and runs
# the program, on programs that report what they were given.
helper_process_script() {
  mkdir -p "${work}/programs/process-helper-process" "${work}/fake"
  cat >"${work}/fake/setpriv" <<'SETPRIV'
#!/bin/sh
echo "$*" >>"${SETPRIV_LOG}"
while [ "${1#--}" != "$1" ]; do shift; done
exec "$@"
SETPRIV
  # shellcheck disable=SC2016 # The program's shell expands these.
  printf '#!/bin/sh\n[ -d "$1" ] && [ -w "$1" ] || exit 3\n' \
    >"${work}/programs/process-helper-process/test_ok"
  printf '#!/bin/sh\nexit 1\n' >"${work}/programs/process-helper-process/test_bad"
  chmod +x "${work}/fake/setpriv" "${work}"/programs/process-helper-process/test_*
  export SETPRIV_LOG="${work}/setpriv.log"
  # shellcheck disable=SC1090
  (source "${audit}" && PATH="${work}/fake:${PATH}" sh -c "${HELPER_PROCESS_TESTS}" sh "${work}/programs" "$@")
}

# Covers: scene-workers R9, R10, R12
@test "the process helper's container script runs each program as 65534 with only CAP_SETUID and CAP_SETGID, in a scratch folder anyone may write" {
  run helper_process_script process-helper-process/test_bad process-helper-process/test_ok

  [[ "${status}" -eq 1 ]]
  [[ "$(wc -l <"${work}/setpriv.log")" -eq 2 ]]
  run sort -u "${work}/setpriv.log"
  [[ "${#lines[@]}" -eq 2 ]]
  [[ "${lines[0]}" == "--reuid=65534 --regid=65534 --clear-groups --bounding-set=-all,+setuid,+setgid --inh-caps=-all,+setuid,+setgid --ambient-caps=-all,+setuid,+setgid "* ]]
}

# Covers: scene-workers R9, R10, R12
@test "the process helper's container script passes when every program does" {
  run helper_process_script process-helper-process/test_ok

  [[ "${status}" -eq 0 ]]
}

# Expects the container run line $1 to have no network and no other user, and
# the checkout and the gate's build mounted read-only.
expect_a_networkless_container_over_the_gate_build() {
  local line="$1"

  [[ "${line}" == *"--network none "* ]]
  [[ "${line}" != *"--user"* ]]
  [[ "${line}" == *"-v ${work}/repo:/os:ro "* ]]
  [[ "${line}" == *"-v myfoss-os-build-obj${suffix}:/os/build/obj:ro "* ]]
}

# Covers: seat-helper-split R2, R30
@test "the device-helper-folder programs run as root in a container with only CAP_CHOWN, from the gate's build" {
  export LISTING=$'core/test_a src/a.c\ndevice-helper-folder/test_f src/f.cc\ndevice-helper-sys/test_q src/q.cc'

  audit_function device_folder_tests

  [[ "${status}" -eq 0 ]]
  docker_lines 'device-helper-folder/test_f'
  [[ "${#lines[@]}" -eq 1 ]]
  line="${lines[0]}"
  [[ "${line}" == *"--cap-drop ALL "* ]]
  [[ "${line}" == *"--cap-add CHOWN "* ]]
  [[ "${line}" != *"--cap-add "*"--cap-add "* ]]
  expect_a_networkless_container_over_the_gate_build "${line}"
  [[ "${line}" == *" /os/build/obj/tests/gate device-helper-folder/test_f"* ]]
  [[ "${line}" != *"device-helper-sys/test_q"* ]]
}

# Covers: seat-helper-split R2, R30
@test "a device-helper-folder program that fails fails the check" {
  export LISTING=$'device-helper-folder/test_f src/f.cc' DEVICE_FOLDER_FAILS=1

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

# The container's script, over programs that report what they were given.
device_folder_script() {
  mkdir -p "${work}/programs/device-helper-folder"
  # shellcheck disable=SC2016 # The program's shell expands these.
  printf '#!/bin/sh\n[ -d "$1" ] && [ -w "$1" ] && echo "$1" >>"${SCRATCH_LOG}" || exit 3\n' \
    >"${work}/programs/device-helper-folder/test_ok"
  printf '#!/bin/sh\nexit 1\n' >"${work}/programs/device-helper-folder/test_bad"
  chmod +x "${work}"/programs/device-helper-folder/test_*
  export SCRATCH_LOG="${work}/scratch.log"
  # shellcheck disable=SC1090
  (source "${audit}" && sh -c "${DEVICE_FOLDER_TESTS}" sh "${work}/programs" "$@")
}

# Covers: seat-helper-split R2, R30
@test "the device-helper-folder container's script gives each program a scratch folder of its own, and runs them all" {
  run device_folder_script device-helper-folder/test_bad device-helper-folder/test_ok device-helper-folder/test_ok

  [[ "${status}" -eq 1 ]]
  [[ "$(wc -l <"${work}/scratch.log")" -eq 2 ]]
  [[ "$(sort -u "${work}/scratch.log" | wc -l)" -eq 2 ]]
}

# Covers: seat-helper-split R2, R30
@test "the device-helper-folder container's script passes when every program does" {
  run device_folder_script device-helper-folder/test_ok

  [[ "${status}" -eq 0 ]]
}

# Covers: seat-helper-split R2, R30
@test "the device folder tests run after the libudev programs" {
  run grep -nE "^  check '(udev tests as display|device folder tests)'" scripts/audit
  [[ "${lines[0]}" == *"check 'udev tests as display' udev_tests_as_display" ]]
  [[ "${lines[1]}" == *"check 'device folder tests' device_folder_tests" ]]
}

# Covers: seat-helper-split R14, R30
@test "the process-helper-process programs run in a container with only the launcher's capabilities, from the gate's build" {
  export LISTING=$'core/test_a src/a.c\nprocess-helper-process/test_p src/p.cc\nprocess-helper-sys/test_q src/q.cc'

  audit_function process_helper_tests

  [[ "${status}" -eq 0 ]]
  docker_lines 'setpriv'
  [[ "${#lines[@]}" -eq 1 ]]
  line="${lines[0]}"
  [[ "${line}" == *"--cap-drop ALL "* ]]
  [[ "${line}" == *"--cap-add SETUID "* ]]
  [[ "${line}" == *"--cap-add SETGID "* ]]
  [[ "${line}" == *"--cap-add SETPCAP "* ]]
  expect_a_networkless_container_over_the_gate_build "${line}"
  [[ "${line}" == *" /os/build/obj/tests/gate process-helper-process/test_p "* ]]
  [[ "${line}" != *"process-helper-sys/test_q"* ]]
}

# Covers: seat-helper-split R14, R30
@test "a process-helper-process program that fails fails the check" {
  export LISTING=$'process-helper-process/test_p src/p.cc' HELPER_PROCESS_FAILS=1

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

# Covers: seat-helper-split R14, R30
@test "the process helper tests run as the last check, after the device folder tests" {
  run grep -nE "^  check '(device folder tests|process helper tests)'" scripts/audit
  [[ "${lines[0]}" == *"check 'device folder tests' device_folder_tests" ]]
  [[ "${lines[1]}" == *"check 'process helper tests' process_helper_tests" ]]
}

# Covers: process-identities R18, gui-toolchain R42
@test "the amd64 check also runs sandbox-check's usage tests and the toolchain's tests" {
  audit_function amd64_tools
  [[ "${status}" -eq 0 ]]
  run grep -- '--platform linux/amd64' "${DOCKER_LOG}"
  [[ "${output}" == *"-v myfoss-os-build-obj${suffix}:/os/build/obj"* ]]
  [[ "${output}" == *"bats tests/build/tools.bats tests/build/sandbox_check.bats tests/build/toolchain.bats" ]]
}

# Covers: process-identities Q1
@test "mutmut runs on each changed tool module under its full tools. name" {
  printf '#!/bin/sh\nprintf "tools/identgen/identities.py\\ntools/pathgen/__init__.py\\n"\n' \
    >"${work}/bin/git"
  export BASE_BRANCH=master
  audit_function mutation_tests
  [[ "${status}" -eq 0 ]]
  run grep '/mutmut run ' "${DOCKER_LOG}"
  [[ "${output}" == *"/mutmut run tools.identgen.identities.* tools.pathgen.*" ]]
}

# Covers: console-shell R7
@test "the pristine check runs vendortree over every source with no network" {
  vendor_packages
  audit_function vendor_pristine
  [[ "${status}" -eq 0 ]]
  run grep vendortree "${DOCKER_LOG}"
  [[ "${output}" == *"--network none"* ]]
  [[ "${output}" == *"$(mount_of kernel/org.a)"* ]]
  [[ "${output}" == *"$(mount_of libs/org.b)"* ]]
  [[ "${output}" == *"-w /os "* ]]
  [[ "${output}" != *PYTHONPATH* ]]
  [[ "${output}" == *"/opt/solibre-python/bin/python -m tools.vendortree check vendor/kernel/org.a/src vendor/libs/org.b/src" ]]
}

# Covers: console-shell R7
@test "a failing pristine check fails the audit step" {
  vendor_packages
  cat >"${work}/bin/docker" <<'DOCKER'
#!/bin/sh
exit 1
DOCKER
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
echo "make $*" >>"${DOCKER_LOG}"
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
  run grep '^make ' "${DOCKER_LOG}"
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
  [[ "${lines[0]}" == *"check 'vendor sources pristine' vendor_pristine" ]]
  [[ "${lines[1]}" == *"check 'no-change build' no_change_build" ]]
  [[ "${lines[2]}" == *"check 'smoke test'"* ]]
}

# Covers: display-core Q2
@test "fuzz runs the Makefile's _fuzz offline with the build and vendor folders" {
  vendor_packages

  audit_function fuzz

  [[ "${status}" -eq 0 ]]
  run grep -- '_fuzz' "${DOCKER_LOG}"
  [[ "${#lines[@]}" -eq 1 ]]
  [[ "${output}" == *"--network none"* ]]
  [[ "${output}" == *"-v myfoss-os-build-obj${suffix}:/os/build/obj"* ]]
  [[ "${output}" == *"$(mount_of kernel/org.a)"* ]]
  [[ "${output}" == *" make -s _fuzz" ]]
}

# Covers: display-core Q2
@test "fuzz fails when a harness does" {
  vendor_packages
  export FUZZ_FAILS=1

  audit_function fuzz

  [[ "${status}" -eq 1 ]]
}

# Covers: display-core Q2
@test "fuzz runs after c++ edges, before the disk manifest" {
  run grep -nE "^  check '(c\+\+ edges|fuzz|disk manifest)'" scripts/audit
  [[ "${lines[0]}" == *"check 'c++ edges' cxx_edges" ]]
  [[ "${lines[1]}" == *"check 'fuzz' fuzz" ]]
  [[ "${lines[2]}" == *"check 'disk manifest'"* ]]
}

# Covers: seat-helper-split R5, R6
@test "helper imports checks each helper the build made, offline with the build and vendor folders" {
  vendor_packages

  audit_function helper_imports

  [[ "${status}" -eq 0 ]]
  run grep -- '-imports' "${DOCKER_LOG}"
  [[ "${#lines[@]}" -eq 1 ]]
  [[ "${output}" == *"--network none"* ]]
  [[ "${output}" == *"-v myfoss-os-build-obj${suffix}:/os/build/obj"* ]]
  [[ "${output}" == *"$(mount_of kernel/org.a)"* ]]
  [[ "${output}" == *" make -s _device-helper-imports _process-helper-imports" ]]
}

# Covers: seat-helper-split R5, R6
@test "helper imports fails when the check does" {
  vendor_packages
  export HELPER_IMPORTS_FAIL=1

  audit_function helper_imports

  [[ "${status}" -eq 1 ]]
}

# Covers: seat-helper-split R5, R6
@test "helper imports runs after udev imports, before c++ edges" {
  run grep -nE "^  check '(udev imports|helper imports|c\+\+ edges)'" scripts/audit
  [[ "${lines[0]}" == *"check 'udev imports' udev_imports" ]]
  [[ "${lines[1]}" == *"check 'helper imports' helper_imports" ]]
  [[ "${lines[2]}" == *"check 'c++ edges'"* ]]
}

# Covers: parallel-checkouts R5, R6, R7
@test "the images are those the image builder names, and the build volume carries the suffix of a linked worktree" {
  audit_function build_amd64_image
  [[ "${status}" -eq 0 ]]
  run grep '^build-image' "${DOCKER_LOG}"
  [[ "${output}" == 'build-image --amd64 --quiet' ]]

  audit_function amd64_tools
  run grep -- 'run --rm --name [^ ]* --platform linux/amd64' "${DOCKER_LOG}"
  [[ "${output}" == *" the-amd64-image bats "* ]]

  export LISTING=$'core/test_a src/a.c'
  audit_function c_mutation_tests
  docker_lines ' sh core/test_a '
  [[ "${output}" == *" the-dev-image "* ]]
  [[ "${output}" == *"myfoss-os-build-obj${suffix}:"* ]]
}

# Covers: two-instances R6, R38
@test "start_run takes the dev image's tag from the image builder, and the amd64 image's from its hash" {
  run sed -n '/^set_images() {/,/^}/p' "${audit}"
  # shellcheck disable=SC2016 # The audit's own text.
  [[ "${output}" == *'IMAGE="$(image_builder --quiet)"'* ]]
  # shellcheck disable=SC2016 # The audit's own text.
  [[ "${output}" == *'IMAGE_AMD64="$(amd64_image "${IMAGE##*:}")"'* ]]
}

# Covers: parallel-checkouts R7
@test "a main checkout's names have no suffix" {
  rm -f "${work}/repo/.git"
  mkdir "${work}/repo/.git"
  vendor_packages

  audit_function vendor_mounts
  [[ "${output}" == "--mount"$'\n'"$(mount_of kernel/org.a)"$'\n--mount\n'"$(mount_of libs/org.b)" ]]

  audit_function build_amd64_image
  run grep '^build-image' "${DOCKER_LOG}"
  [[ "${output}" == 'build-image --amd64 --quiet' ]]
}

# Covers: parallel-checkouts R6
@test "a suffix helper that fails stops the audit's naming" {
  printf '#!/bin/sh\nexit 1\n' >"${work}/repo/scripts/checkout-suffix.sh"

  audit_function vendor_mounts

  [[ "${status}" -ne 0 ]]
}

# Covers: parallel-checkouts R25
@test "JOBS reaches the build's make through the environment" {
  # shellcheck disable=SC2016 # The fake make expands these when it runs.
  printf '#!/bin/sh\necho "make $* JOBS=${JOBS-unset}" >>"${DOCKER_LOG}"\n' \
    >"${work}/bin/make"
  vendor_packages
  export JOBS=4

  audit_function build_outputs

  [[ "${status}" -eq 0 ]]
  run grep '^make build' "${DOCKER_LOG}"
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

@test "each program's mutation run prints its start and its end" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b src/b.c'
  export FAILING_PROGRAM=core/test_a
  audit_function c_mutation_tests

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
  run sed -n '/^main() {/,/^}/p' "${audit}"
  [[ "${output}" == *"check 'gate"* || "${output}" == *"gate_step"* ]]
  [[ "${output}" != *"vulnerabilit"* ]]
  [[ "${output}" != *"grype"* && "${output}" != *"trivy"* ]]
}

@test "the audit ends with its slowest steps" {
  run grep -A1 '^  check .process helper tests' "${audit}"
  [[ "${lines[1]}" == '  step::print_slowest' ]]
}

# Covers: shared-store R9
@test "the shell coverage run removes its parts once it has merged them" {
  audit_function shell_coverage
  [[ "${status}" -eq 0 ]]
  [[ ! -e "${work}/repo/build/coverage/shell-parts" ]]
  run grep -c 'kcov --merge' "${DOCKER_LOG}"
  [[ "${output}" -eq 1 ]]
}

# Covers: shared-store R9
@test "the mutation tests remove their copies once they have scored them, or failed" {
  audit_function mutation_tests
  [[ "${status}" -eq 0 ]]
  [[ "$(grep -c 'rm -rf mutants' "${DOCKER_LOG}")" -eq 2 ]]
  [[ "$(tail -n 1 "${DOCKER_LOG}")" == *"rm -rf mutants" ]]

  : >"${DOCKER_LOG}"
  export MUTMUT_FAILS=1
  audit_function mutation_tests
  [[ "${status}" -ne 0 ]]
  [[ "$(tail -n 1 "${DOCKER_LOG}")" == *"rm -rf mutants" ]]
}

# Runs a script that sources the audit, starts a run, makes what only the
# audit makes, changes the file the disk manifest check changes, and ends as
# the argument says.
run_started() {
  mkdir -p "${work}/repo/config"
  printf 'original\n' >"${work}/repo/config/paths.kdl"
  cat >"${work}/started.bash" <<SCRIPT
cd "${work}/repo" && PATH="${work}/bin:\$PATH" && source "${audit}"
start_run
printf '%s' "\${CLEANUP_DIR}" >"${work}/dir"
mkdir -p mutants build/coverage/shell-parts
: >"\${CLEANUP_DIR}/a-temporary-file"
cp config/paths.kdl "\${PATHS_BACKUP}"
printf 'changed\n' >config/paths.kdl
$1
SCRIPT
  SOLIBRE_DISK_FLOOR_GB=0 run bash "${work}/started.bash"
}

# Covers: shared-store R4, R5, R6, R9
@test "a run of the audit leaves nothing and restores the paths file, after a success or a failure" {
  local ending
  for ending in 0 3; do
    run_started "exit ${ending}"
    [[ "${status}" -eq "${ending}" ]]
    [[ ! -e "$(cat "${work}/dir")" ]]
    [[ ! -e "${work}/repo/mutants" && ! -e "${work}/repo/build/coverage/shell-parts" ]]
    [[ "$(cat "${work}/repo/config/paths.kdl")" == original ]]
  done
}

# Covers: shared-store R4, R28
@test "a run makes the volume of its Mull reports, and gives it back at the end" {
  local ending volume
  for ending in 0 3; do
    : >"${DOCKER_LOG}"
    run_started "exit ${ending}"
    [[ "${status}" -eq "${ending}" ]]
    volume="$(sed -n 's/^volume create //p' "${DOCKER_LOG}")"
    [[ "${volume}" == "myfoss-os-run-audit-p"*"${suffix}" ]]
    [[ "$(grep -c "^volume rm ${volume}\$" "${DOCKER_LOG}")" -eq 1 ]]
  done
}

# Covers: shared-store R4, R5, R6, R9
@test "INT and TERM end a run of the audit with 130 and 143, leaving nothing and the paths file restored" {
  local signal
  for signal in INT:130 TERM:143; do
    run_started "kill -${signal%:*} \$\$; sleep 5"
    [[ "${status}" -eq "${signal#*:}" ]]
    [[ ! -e "$(cat "${work}/dir")" ]]
    [[ ! -e "${work}/repo/mutants" && ! -e "${work}/repo/build/coverage/shell-parts" ]]
    [[ "$(cat "${work}/repo/config/paths.kdl")" == original ]]
  done
}

# Covers: shared-store R1
@test "a run of the audit or of scan-dev-image starts with the floor, then its cleanup" {
  run sed -n '/^start_run() {/,/^}/p' "${audit}"
  [[ "${lines[1]}" == '  set_names' ]]
  [[ "${lines[2]}" == '  disk_floor || exit' ]]
  [[ "${lines[3]}" == '  set_images || exit' ]]
  # shellcheck disable=SC2016 # The line is the audit's own text.
  [[ "${lines[4]}" == '  cleanup_init "${CHECKOUT_SUFFIX}"' ]]
  run grep -c '^  start_run$' "${audit}" "${BATS_TEST_DIRNAME}/../../scripts/scan-dev-image"
  [[ "${lines[0]}" == *:1 && "${lines[1]}" == *:1 ]]
}

# Covers: shared-store R34
@test "the C mutation tests end by trimming the store, which the container may write" {
  export LISTING='core/test_a src/a.c'
  audit_function c_mutation_tests
  [[ "${status}" -eq 0 ]]
  docker_lines 'tools.store --store /store trim'
  [[ "${#lines[@]}" -eq 1 ]]
  [[ "${lines[0]}" == *" -v myfoss-os-store:/store "* ]]
  [[ "${lines[0]}" != *":/os "* || "${lines[0]}" == *":/os:ro "* ]]
  [[ "${lines[0]}" == *"--network none"* ]]
  [[ "$(grep -n 'mull-runner' "${DOCKER_LOG}" | tail -n1 | cut -d: -f1)" -lt "$(grep -n 'tools.store' "${DOCKER_LOG}" | tail -n1 | cut -d: -f1)" ]]
}

# Covers: shared-store R34
@test "the C mutation tests trim the store when they fail, and still fail" {
  export LISTING=$'core/test_a src/a.c\ncore/test_b src/b.c' FAILING_PROGRAM=core/test_a
  audit_function c_mutation_tests
  [[ "${status}" -eq 1 ]]
  docker_lines 'tools.store --store /store trim'
  [[ "${#lines[@]}" -eq 1 ]]
}

# Covers: shared-store R34
@test "the C mutation tests trim the store even when the listing fails" {
  export LIST_FAILS=1
  audit_function c_mutation_tests
  [[ "${status}" -eq 1 ]]
  docker_lines 'tools.store --store /store trim'
  [[ "${#lines[@]}" -eq 1 ]]
}

# Covers: shared-store R33
@test "the audit's trim passes SOLIBRE_STORE_CAP_GB on only when it is set" {
  export LISTING='core/test_a src/a.c'
  audit_function c_mutation_tests
  docker_lines 'tools.store --store /store trim'
  [[ "${lines[0]}" != *SOLIBRE_STORE_CAP_GB* ]]
  : >"${DOCKER_LOG}"
  export SOLIBRE_STORE_CAP_GB=7
  audit_function c_mutation_tests
  docker_lines 'tools.store --store /store trim'
  [[ "${lines[0]}" == *" -e SOLIBRE_STORE_CAP_GB "* ]]
}
