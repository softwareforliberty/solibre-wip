# Covers: gate-speed-3 R1, R3, R4; gate-speed-2 R2 to R4

# Which bats files a run runs: the heavy ones only in a full run, every other
# one always, and only the static ones in a static run. Each test works in a
# scratch repository with one commit.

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
    tests/scripts/make_test_cache.bats tests/scripts/noop_stand_ins.bats \
    tests/scripts/quick.bats tests/smoke/scene.txt scripts/smoke-test.sh \
    scripts/other.sh src/a/a.cc Dockerfile docs.md docker/x
  git add -A
  git commit -qm start
  GATE_MODE=commit
}

selected() {
  select_bats tests/scripts/smoke_test.bats tests/scripts/make_noop_build.bats \
    tests/scripts/make_test_cache.bats tests/scripts/noop_stand_ins.bats \
    tests/scripts/quick.bats 2>"${BATS_TEST_TMPDIR}/skipped"
}

# Covers: gate-speed-3 R1, R3
@test "a commit run runs no heavy file and says so for each, on stderr" {
  run selected
  [[ "${output}" == tests/scripts/quick.bats ]]
  [[ "$(cat "${BATS_TEST_TMPDIR}/skipped")" == "skipped: tests/scripts/smoke_test.bats, which only a full run runs
skipped: tests/scripts/make_noop_build.bats, which only a full run runs
skipped: tests/scripts/make_test_cache.bats, which only a full run runs
skipped: tests/scripts/noop_stand_ins.bats, which only a full run runs" ]]
}

# Covers: gate-speed-3 R1
@test "a commit run runs no heavy file whatever changed, the file itself, the image and docker/ included" {
  echo change >>scripts/smoke-test.sh
  echo change >>tests/smoke/scene.txt
  echo change >>tests/scripts/make_noop_build.bats
  echo change >>tests/scripts/noop_stand_ins.bats
  echo 'RUN true' >>Dockerfile
  echo change >>docker/x
  touch src/a/b.cc
  git add -A
  run selected
  [[ "${output}" == tests/scripts/quick.bats ]]
  [[ "$(grep -c '^skipped: ' "${BATS_TEST_TMPDIR}/skipped")" -eq 4 ]]
}

# Covers: gate-speed-3 R3
@test "a commit run prints no skipped line for a file that isn't heavy" {
  run select_bats tests/scripts/quick.bats 2>"${BATS_TEST_TMPDIR}/skipped"
  [[ "${output}" == tests/scripts/quick.bats ]]
  [[ ! -s "${BATS_TEST_TMPDIR}/skipped" ]]
}

# Covers: gate-speed-2 R2
@test "a static run runs exactly the static bats files, whatever changed" {
  # shellcheck disable=SC2034 # The gate's functions read it.
  GATE_MODE=static
  echo change >>scripts/smoke-test.sh
  echo change >>src/a/a.cc
  run select_bats tests/scripts/smoke_test.bats \
    tests/scripts/make_noop_build.bats tests/scripts/quick.bats \
    "${STATIC_BATS[@]}"
  [[ "${output}" == "$(printf '%s\n' "${STATIC_BATS[@]}")" ]]
}

# Covers: gate-speed-2 R3
@test "a commit run and a full run run each static bats file once" {
  local mode
  for mode in commit all; do
    # shellcheck disable=SC2034 # The gate's functions read it.
    GATE_MODE="${mode}"
    run select_bats tests/scripts/quick.bats "${STATIC_BATS[@]}"
    [[ "${output}" == "$(printf '%s\n' tests/scripts/quick.bats "${STATIC_BATS[@]}")" ]]
  done
}

# Prints a line for each of the given files that doesn't exist, isn't among
# the gate's bats files or is a static bats file, naming it. The pathspec
# BATS_PATHSPEC lists every .bats file but those under tests/build/, the host
# tests and the sandbox's own tests.
heavy_problems() {
  local root="${BATS_TEST_DIRNAME}/../.." file
  for file; do
    if [[ ! -f "${root}/${file}" && ! -f "${file}" ]]; then
      printf '%s: no such file\n' "${file}"
    elif [[ "${BATS_PATHSPEC[*]}" != "*.bats :!tests/build/* :!tests/host/* :!docker/step-sandbox/tests/*" ||
      "${file}" != *.bats || "${file}" == tests/build/* ||
      "${file}" == tests/host/* || "${file}" == docker/step-sandbox/tests/* ]]; then
      printf '%s: not among the gate'"'"'s bats files\n' "${file}"
    elif [[ " ${STATIC_BATS[*]} " == *" ${file} "* ]]; then
      printf '%s: a static bats file\n' "${file}"
    fi
  done
}

# Prints each line of the given gate file that isn't a comment and names one
# of the bats tables outside its declaration, select_bats, bats_jobs and
# bats_file_jobs, as <line>: <text>.
outside_tables() {
  awk '
    /^(select_bats|bats_jobs|bats_file_jobs)\(\) \{/ { inside = 1 }
    !inside && $0 !~ /^[[:space:]]*#/ && $0 !~ /^(readonly|declare -gr[A]?) / \
      && $0 ~ /HEAVY_BATS|STATIC_BATS|BATS_SHARDS|BATS_DOCKER_OPTIONS/ {
      print FNR ": " $0
    }
    /^}/ { inside = 0 }
  ' "$1"
}

# Covers: gate-speed-3 R4
@test "each heavy bats file exists, is a gate bats file and isn't static" {
  run heavy_problems "${HEAVY_BATS[@]}"
  [[ -z "${output}" ]]
  ((${#HEAVY_BATS[@]} == 4))
}

# Covers: gate-speed-3 R4
@test "the check of the heavy list names a file that is missing, outside the pathspec or static" {
  local file
  for file in tests/scripts/gone.bats tests/host/x.bats "${STATIC_BATS[0]}"; do
    mkdir -p "${BATS_TEST_TMPDIR}/repo/tests/host"
    touch "${BATS_TEST_TMPDIR}/repo/tests/host/x.bats"
    run heavy_problems "${file}"
    [[ "${output}" == "${file}: "* ]]
  done
}

# Covers: gate-speed-3 R2
@test "a full run runs every bats file" {
  # shellcheck disable=SC2034 # The gate's functions read it.
  GATE_MODE=all
  run selected
  [[ "${output}" == *smoke_test* ]]
  [[ "${output}" == *make_noop_build* ]]
  [[ "${output}" == *make_test_cache* ]]
  [[ "${output}" == *noop_stand_ins* ]]
  [[ "${output}" == *quick.bats* ]]
}

# Covers: gate-speed-3 R1
@test "only the selection and job functions and the tests name the bats tables" {
  local others
  others="$(outside_tables "${BATS_TEST_DIRNAME}/../../scripts/check")"
  printf '%s\n' "${others}"
  [[ -z "${others}" ]]
}

# Covers: gate-speed-3 R1
@test "the table check finds a function that names a table elsewhere" {
  local file="${BATS_TEST_TMPDIR}/check"
  cat >"${file}" <<'EOF'
readonly HEAVY_BATS=(a.bats)
select_bats() {
  printf '%s\n' "${HEAVY_BATS[@]}"
}
other() {
  printf '%s\n' "${BATS_SHARDS[@]}"
}
EOF
  run outside_tables "${file}"
  [[ "${output}" == "6: "*BATS_SHARDS* ]]
  [[ "${#lines[@]}" -eq 1 ]]
}
