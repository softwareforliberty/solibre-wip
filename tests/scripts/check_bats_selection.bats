# Covers: gate-speed R3

# Which bats files a run runs: the slow ones in the gate's table only when a
# file they read changed, every other one always, and all of them in a full
# run. Each test works in a scratch repository with one commit.

setup() {
  # The gate sets its own options and exit trap, which would hide a failure.
  exit_trap="$(trap -p EXIT)"
  # shellcheck source=/dev/null
  source scripts/check
  # Back to bats' own options, which the gate's would replace.
  set +u +o pipefail
  set -e
  eval "${exit_trap}"
  cd "${BATS_TEST_TMPDIR}" || return
  git init -q repo
  cd repo || return
  git config user.email test@example.invalid
  git config user.name test
  mkdir -p tests/scripts tests/smoke scripts src/a docker
  touch tests/scripts/smoke_test.bats tests/scripts/make_noop_build.bats \
    tests/scripts/quick.bats tests/smoke/scene.txt scripts/smoke-test.sh \
    scripts/other.sh src/a/a.cc Dockerfile docs.md
  git add -A
  git commit -qm start
  GATE_MODE=commit
}

selected() {
  select_bats tests/scripts/smoke_test.bats tests/scripts/make_noop_build.bats \
    tests/scripts/quick.bats 2>"${BATS_TEST_TMPDIR}/skipped"
}

@test "with no change only the bats files outside the table run" {
  run selected
  [[ "${output}" == tests/scripts/quick.bats ]]
  grep -q 'skipped: tests/scripts/smoke_test.bats' "${BATS_TEST_TMPDIR}/skipped"
}

@test "an unstaged change to a path a slow file reads runs it" {
  echo change >>scripts/smoke-test.sh
  run selected
  [[ "${output}" == *tests/scripts/smoke_test.bats* ]]
  [[ "${output}" != *make_noop_build* ]]
}

@test "a staged change runs it" {
  echo change >>tests/smoke/scene.txt
  git add tests/smoke/scene.txt
  run selected
  [[ "${output}" == *tests/scripts/smoke_test.bats* ]]
}

@test "a new untracked file under a path runs it" {
  touch src/a/b.cc
  run selected
  [[ "${output}" == *tests/scripts/make_noop_build.bats* ]]
  [[ "${output}" != *smoke_test* ]]
}

@test "a change to the slow bats file itself runs it" {
  echo '# more' >>tests/scripts/make_noop_build.bats
  run selected
  [[ "${output}" == *tests/scripts/make_noop_build.bats* ]]
}

@test "a change to the build image runs every slow file" {
  echo 'RUN true' >>Dockerfile
  run selected
  [[ "${output}" == *smoke_test* ]]
  [[ "${output}" == *make_noop_build* ]]
}

@test "a change no slow file reads runs none of them" {
  echo change >>docs.md
  echo change >>scripts/other.sh
  run selected
  [[ "${output}" == tests/scripts/quick.bats ]]
}

@test "a full run runs every bats file" {
  # shellcheck disable=SC2034 # The gate's functions read it.
  GATE_MODE=all
  run selected
  [[ "${output}" == *smoke_test* ]]
  [[ "${output}" == *make_noop_build* ]]
  [[ "${output}" == *quick.bats* ]]
}

@test "every file in the table exists" {
  local file
  [[ "${#SLOW_BATS[@]}" -eq 3 ]]
  for file in "${!SLOW_BATS[@]}"; do
    [[ -f "${BATS_TEST_DIRNAME}/../../${file}" ]]
  done
}
