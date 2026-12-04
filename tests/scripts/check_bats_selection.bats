# Covers: gate-speed R3; gate-speed-2 R2 to R4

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
  mkdir -p tests/scripts tests/smoke scripts src/a docker \
    src/org.solibre.config/core src/org.solibre.demo/res
  touch tests/scripts/smoke_test.bats tests/scripts/make_noop_build.bats \
    tests/scripts/quick.bats tests/smoke/scene.txt scripts/smoke-test.sh \
    scripts/other.sh src/a/a.cc Dockerfile docs.md \
    src/org.solibre.config/core/client.cc src/org.solibre.config/manifest.kdl \
    src/org.solibre.demo/main.cc src/org.solibre.demo/res/a.cc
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

@test "a change to a path make_noop_build's stand-ins replace runs no slow file" {
  echo change >>src/org.solibre.config/core/client.cc
  echo change >>src/org.solibre.demo/main.cc
  run selected
  [[ "${output}" == tests/scripts/quick.bats ]]
  grep -q 'skipped: tests/scripts/make_noop_build.bats' \
    "${BATS_TEST_TMPDIR}/skipped"
}

@test "a change beside those paths in the same bundle runs make_noop_build" {
  echo change >>src/org.solibre.config/manifest.kdl
  run selected
  [[ "${output}" == *tests/scripts/make_noop_build.bats* ]]
}

@test "a left-out glob doesn't reach into a folder below it" {
  echo change >>src/org.solibre.demo/res/a.cc
  run selected
  [[ "${output}" == *tests/scripts/make_noop_build.bats* ]]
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

# Covers: gate-speed-2 R4
@test "each static bats file exists, is a gate bats file and isn't slow" {
  local root="${BATS_TEST_DIRNAME}/../.." file bad=()
  for file in "${STATIC_BATS[@]}"; do
    if [[ ! -f "${root}/${file}" ]]; then
      bad+=("${file}: no such file")
    # BATS_PATHSPEC: every .bats file but those under tests/build/, the host
    # tests and the sandbox's own tests.
    elif [[ "${BATS_PATHSPEC[*]}" != "*.bats :!tests/build/* :!tests/host/* :!docker/step-sandbox/tests/*" ||
      "${file}" != *.bats || "${file}" == tests/build/* ]]; then
      bad+=("${file}: not among the gate's bats files")
    elif [[ -n "${SLOW_BATS[${file}]+set}" ]]; then
      bad+=("${file}: a slow bats file")
    fi
  done
  printf '%s\n' "${bad[@]}"
  ((${#bad[@]} == 0))
  ((${#STATIC_BATS[@]} > 0))
}

@test "a full run runs every bats file" {
  # shellcheck disable=SC2034 # The gate's functions read it.
  GATE_MODE=all
  run selected
  [[ "${output}" == *smoke_test* ]]
  [[ "${output}" == *make_noop_build* ]]
  [[ "${output}" == *quick.bats* ]]
}

# The paths a slow bats file names that it makes in its own scratch tree,
# rather than reads from the checkout.
declare -grA MADE_IN_SCRATCH=(
  ['tests/scripts/make_noop_build.bats']='tests/org.solibre.config'
)

# Prints each path of the checkout the given bats file names: a bundle's
# source or test folder, a shared test folder, a script, a tool or gcovr.cfg.
named_paths() {
  grep -oE '(src|tests)/org\.solibre\.[a-z-]+|tests/(support|smoke)|scripts/[A-Za-z0-9_-]+\.sh|tools/[a-z]+|gcovr\.cfg' \
    "$1" | sort -u
}

@test "every path of the checkout a slow bats file names is among its paths" {
  local file named path covered missing=()
  for file in "${!SLOW_BATS[@]}"; do
    read -ra paths <<<"${SLOW_BATS[${file}]//$'\n'/ }"
    while IFS= read -r named; do
      [[ " ${MADE_IN_SCRATCH[${file}]-} " != *" ${named} "* ]] || continue
      covered=false
      for path in "${paths[@]}"; do
        # shellcheck disable=SC2053 # A path may be a glob, such as scripts/smoke-*.sh.
        if [[ "${named}" == ${path%/}* ]]; then
          covered=true
        fi
      done
      [[ "${covered}" == true ]] || missing+=("${file}: ${named}")
    done < <(named_paths "${BATS_TEST_DIRNAME}/../../${file}")
  done
  printf '%s\n' "${missing[@]}"
  ((${#missing[@]} == 0))
}

@test "the guard reads each bundle, script and tool a bats file names, once" {
  # shellcheck disable=SC2016 # The fake bats file holds the expansion.
  printf 'cp src/org.solibre.config/a.cc scripts/mkdisk.sh tools/pathgen "${work}"\nsrc/org.solibre.config\n' \
    >"${BATS_TEST_TMPDIR}/fake.bats"
  run named_paths "${BATS_TEST_TMPDIR}/fake.bats"
  [[ "${output}" == "scripts/mkdisk.sh
src/org.solibre.config
tools/pathgen" ]]
}

@test "every file in the table exists" {
  local file
  [[ "${#SLOW_BATS[@]}" -eq 3 ]]
  for file in "${!SLOW_BATS[@]}"; do
    [[ -f "${BATS_TEST_DIRNAME}/../../${file}" ]]
  done
}
