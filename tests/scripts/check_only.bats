# Covers: gate-speed-3 R5, R6, R7, R8, R9, R10, R11

bats_require_minimum_version 1.5.0

# scripts/check --only <name>: the gate's main, with a stand-in Instance and
# stand-in tools, runs one check and nothing else. The stand-in records each
# call it gets, so a test says what the run opened and ran.

setup() {
  repo="${PWD}"
  # The gate sets its own options and exit trap, which would hide a failure.
  exit_trap="$(trap -p EXIT)"
  # shellcheck source=/dev/null
  source scripts/check
  # Back to bats' own options, which the gate's would replace.
  set +u +o pipefail
  set -e
  eval "${exit_trap}"
  calls="${BATS_TEST_TMPDIR}/calls"
  : >"${calls}"
}

# Replaces everything that reaches Docker with a function that records its
# call and, when FAIL_CALLS is set, fails.
stand_in_instance() {
  # shellcheck disable=SC2329 # main calls these.
  disk_floor() { echo "disk_floor" >>"${calls}"; }
  # shellcheck disable=SC2329
  take_checkout_times() { echo "take_checkout_times" >>"${calls}"; }
  # shellcheck disable=SC2329
  instance::open() {
    echo "open $*" >>"${calls}"
    [[ -z "${FAIL_CALLS:-}" ]]
  }
  # shellcheck disable=SC2329
  instance::image_id() {
    echo "image_id" >>"${calls}"
    [[ -z "${FAIL_CALLS:-}" ]] || return 1
    echo stand-in-image
  }
  # shellcheck disable=SC2329
  instance::step() {
    echo "step $*" >>"${calls}"
    [[ -z "${FAIL_CALLS:-}" ]] || return 1
    # The shell files, as shfmt -f lists them.
    if [[ "$*" == *'shfmt -f'* ]]; then
      printf '%s\n' "${LISTED_FILES[@]}"
    fi
    return "${STEP_STATUS:-0}"
  }
  LISTED_FILES=()
}

# Makes a repository with the gate's scripts, a.sh that sources util.sh, an
# unrelated other.sh and the commit that holds them, then changes a.sh.
scratch_repo() {
  scratch="${BATS_TEST_TMPDIR}/scratch"
  mkdir -p "${scratch}/src/org.example.app"
  cp -R "${repo}/scripts" "${repo}/Makefile" "${scratch}/"
  printf '#!/bin/sh\n# shellcheck source=util.sh\n. ./util.sh\n' >"${scratch}/a.sh"
  printf '#!/bin/sh\nlib() { :; }\n' >"${scratch}/util.sh"
  printf '#!/bin/sh\necho b\n' >"${scratch}/other.sh"
  : >"${scratch}/src/org.example.app/file"
  cd "${scratch}" || return
  git init -q .
  git add -A
  git -c user.name=t -c user.email=t@t.invalid -c commit.gpgsign=false \
    commit -q -m start
  printf '# changed\n' >>a.sh
}

# Prints the name of each check a host_check line registers, one a line.
host_check_names() {
  local quoted name
  while IFS= read -r quoted; do
    eval "name=${quoted}"
    printf '%s\n' "${name}"
  done < <(grep -oE "^ +host_check '[^']*'(\"'\"'[^']*')*" "${repo}/scripts/check" \
    | sed -E "s/^ +host_check //")
}

@test "every host check, named alone, passes with an Instance whose every call fails" {
  stand_in_instance
  scratch_repo
  FAIL_CALLS=1
  local name count=0
  while IFS= read -r name; do
    run main --only "${name}"
    [[ "${status}" -eq 0 ]] || {
      echo "${name}: ${output}"
      return 1
    }
    count=$((count + 1))
  done < <(host_check_names)
  # The gate has dozens of them.
  ((count > 60))
  [[ ! -s "${calls}" ]] || {
    cat "${calls}"
    return 1
  }
}

@test "no check with an unknown name: exit 2, saying so, with nothing opened and no summary" {
  stand_in_instance
  scratch_repo
  run main --all --only 'no such check'
  [[ "${status}" -eq 2 ]]
  [[ "${output}" == *'no check named no such check'* ]]
  [[ "${output}" != *'took:'* ]]
  [[ ! -s "${calls}" ]]
}

@test "only 'bundle ids' passes in a scratch clone, with no docker call and no instance" {
  scratch_repo
  mkdir "${BATS_TEST_TMPDIR}/bin"
  printf '#!/bin/sh\necho "$@" >>"%s/docker-calls"\nexit 1\n' \
    "${BATS_TEST_TMPDIR}" >"${BATS_TEST_TMPDIR}/bin/docker"
  chmod +x "${BATS_TEST_TMPDIR}/bin/docker"
  run env PATH="${BATS_TEST_TMPDIR}/bin:${PATH}" bash scripts/check --only 'bundle ids'
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *'ok: bundle ids'* ]]
  [[ ! -e "${BATS_TEST_TMPDIR}/docker-calls" ]]
}

@test "a host check that fails alone exits 1 and names itself, opening nothing" {
  stand_in_instance
  scratch_repo
  mkdir "${scratch}/src/not-a-bundle"
  : >"${scratch}/src/not-a-bundle/file"
  git add -A
  run main --only 'bundle ids'
  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *'==> bundle ids failed'* ]]
  [[ "${output}" == *'Failed: bundle ids'* ]]
  [[ ! -s "${calls}" ]]
}

@test "shell format and shell lint open the run before the shell files are listed" {
  stand_in_instance
  scratch_repo
  LISTED_FILES=(a.sh other.sh util.sh)
  local name
  for name in 'shell format' 'shell lint'; do
    : >"${calls}"
    run main --only "${name}"
    [[ "${status}" -eq 0 ]]
    mapfile -t lines <"${calls}"
    [[ "${lines[0]}" == disk_floor ]]
    [[ "${lines[1]}" == take_checkout_times ]]
    [[ "${lines[2]}" == 'open run' ]]
    [[ "${lines[3]}" == *'shfmt -f'* ]]
  done
}

@test "shell lint lints the changed files and those joined to them, and with --all every file" {
  stand_in_instance
  scratch_repo
  LISTED_FILES=(a.sh other.sh util.sh)
  run main --only 'shell lint'
  [[ "${status}" -eq 0 ]]
  grep -q 'step plain -- shellcheck a.sh util.sh$' "${calls}"
  : >"${calls}"
  run main --all --only 'shell lint'
  [[ "${status}" -eq 0 ]]
  grep -q 'step plain -- shellcheck a.sh other.sh util.sh src/org.gnu.bash/profile$' "${calls}"
}

@test "only the shell checks list the shell files" {
  stand_in_instance
  scratch_repo
  run main --only 'make lint'
  [[ "${status}" -eq 0 ]]
  run ! grep -q 'shfmt' "${calls}"
  grep -q 'step plain -- checkmake Makefile' "${calls}"
}

@test "the sandbox check runs with and without --all, and opens the shared instance" {
  stand_in_instance
  scratch_repo
  # shellcheck disable=SC2329 # main calls it.
  sandbox_tests() { echo sandbox_tests >>"${calls}"; }
  local args
  for args in '--only sandbox' '--all --only sandbox'; do
    : >"${calls}"
    # shellcheck disable=SC2086 # The words are the arguments.
    run main ${args}
    [[ "${status}" -eq 0 ]]
    [[ "$(grep -c . "${calls}")" -eq 5 ]]
    grep -qx 'open run' "${calls}"
    grep -qx 'open shared' "${calls}"
    grep -qx sandbox_tests "${calls}"
  done
}

@test "any other check opens no shared instance and runs no sandbox check" {
  stand_in_instance
  scratch_repo
  # shellcheck disable=SC2329
  sandbox_tests() { echo sandbox_tests >>"${calls}"; }
  run main --all --only 'make lint'
  [[ "${status}" -eq 0 ]]
  run ! grep -q 'shared' "${calls}"
  run ! grep -q sandbox_tests "${calls}"
}

@test "runs_sandbox_tests: a full run without --only, or --only sandbox in any mode" {
  read_mode --all
  runs_sandbox_tests
  read_mode --only sandbox
  runs_sandbox_tests
  read_mode --all --only sandbox
  runs_sandbox_tests
  read_mode
  run ! runs_sandbox_tests
  read_mode --static
  run ! runs_sandbox_tests
  read_mode --all --only tests
  run ! runs_sandbox_tests
}

@test "only the tests check trims the store" {
  stand_in_instance
  scratch_repo
  run main --only 'make lint'
  [[ "${status}" -eq 0 ]]
  run ! grep -q 'step store' "${calls}"
  : >"${calls}"
  run main --only tests
  [[ "${status}" -eq 0 ]]
  grep -q 'step store' "${calls}"
  grep -q 'step obj .*make .*_test' "${calls}"
}

@test "the check's time lines, its output when it fails, and the summary, with status 1" {
  stand_in_instance
  scratch_repo
  run main --only 'make lint'
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *'start: make lint'* ]]
  [[ "${output}" == *'ok: make lint'* ]]
  [[ "${output}" == *'took: '*' s in all'* ]]
  [[ "${output}" != *'Failed:'* ]]
  # shellcheck disable=SC2329
  instance::step() {
    echo 'the lint said no'
    return 1
  }
  run main --only 'make lint'
  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *'==> make lint failed'* ]]
  [[ "${output}" == *'the lint said no'* ]]
  [[ "${output}" == *'took: '*' s in all'* ]]
}

@test "--only 'shell tests' in a commit run says which heavy files it skipped, and no other --only does" {
  stand_in_instance
  scratch_repo
  local file
  for file in "${HEAVY_BATS[@]}" tests/scripts/light.bats; do
    mkdir -p "${file%/*}"
    : >"${file}"
  done
  git add -A
  # shellcheck disable=SC2329 # main calls it.
  bats_in_parallel() { printf '%s\n' "$@" >"${BATS_TEST_TMPDIR}/bats-files"; }
  run --separate-stderr main --only 'shell tests'
  [[ "${status}" -eq 0 ]]
  grep -qx tests/scripts/light.bats "${BATS_TEST_TMPDIR}/bats-files"
  for file in "${HEAVY_BATS[@]}"; do
    [[ "${stderr}" == *"skipped: ${file}, which only a full run runs"* ]]
    run ! grep -qx -e "${file}" "${BATS_TEST_TMPDIR}/bats-files"
  done
  run --separate-stderr main --all --only 'shell tests'
  [[ "${status}" -eq 0 ]]
  [[ "${stderr}" != *skipped:* ]]
  for file in "${HEAVY_BATS[@]}"; do
    grep -qx -e "${file}" "${BATS_TEST_TMPDIR}/bats-files"
  done
  run --separate-stderr main --only 'make lint'
  [[ "${stderr}" != *skipped:* ]]
}
