# The full-run pass component: scripts/full-run-pass.sh owns a clean checkout's
# tree and the store entry that says a full run passed every check on it.

bats_require_minimum_version 1.5.0

# Covers: gate-speed-3 R18
@test "only scripts/check and scripts/audit source full-run-pass.sh" {
  # The tests run in a step, where there is no git: search the files.
  run grep -rlE '(^|[;&|[:space:]])(source|\.)[[:space:]].*full-run-pass\.sh' \
    Makefile scripts tests tools docker \
    --exclude=audit --exclude=check --exclude=full-run-pass.sh \
    --exclude=full_run_pass.bats --exclude-dir=breaches

  # grep finds nothing, status 1, when no other file sources it.
  [[ "${status}" -eq 1 ]]
  [[ -z "${output}" ]]
}

# shellcheck disable=SC2329,SC2034 # Sourced code uses the stand-ins.
setup() {
  work="$(mktemp -d)"
  # A stand-in for Instance's library: the step's command runs here, against a
  # scratch store the case names in STORE.
  instance::step() {
    shift 2
    "$@"
  }
  # shellcheck source=/dev/null
  source scripts/full-run-pass.sh
  VENV=/opt/solibre-python/bin
  STORE="${work}/store"
  mkdir -p "${STORE}"
  repo="${work}/repo"
  git init -q "${repo}"
  git -C "${repo}" config user.email t@example.com
  git -C "${repo}" config user.name t
  printf 'one\n' >"${repo}/a"
  git -C "${repo}" add a
  git -C "${repo}" commit -q -m one
}

teardown() {
  rm -rf -- "${work}"
}

# Covers: gate-speed-3 R18
@test "the clean tree of a clean checkout is HEAD's tree" {
  cd "${repo}"
  run full_run_pass::clean_tree
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "$(git rev-parse 'HEAD^{tree}')" ]]
  [[ "${output}" =~ ^[0-9a-f]{40}$ ]]
}

# Covers: gate-speed-3 R18
@test "a checkout with a change or an untracked file has no clean tree" {
  cd "${repo}"
  printf 'two\n' >a
  run full_run_pass::clean_tree
  [[ -z "${output}" ]]
  git checkout -q a
  : >new
  run full_run_pass::clean_tree
  [[ -z "${output}" ]]
}

# Covers: gate-speed-3 R18, R20
@test "a recorded tree is found" {
  full_run_pass::record 1111111111111111111111111111111111111111
  full_run_pass::found 1111111111111111111111111111111111111111
}

# Covers: gate-speed-3 R18
@test "another tree is not found" {
  full_run_pass::record 1111111111111111111111111111111111111111
  run full_run_pass::found 2222222222222222222222222222222222222222
  [[ "${status}" -ne 0 ]]
}

# Covers: gate-speed-3 R18
@test "a tree is not found before anything is recorded" {
  run full_run_pass::found 1111111111111111111111111111111111111111
  [[ "${status}" -ne 0 ]]
}

# Covers: gate-speed-3 R20
@test "an unreadable store finds nothing" {
  full_run_pass::record 1111111111111111111111111111111111111111
  STORE="${work}/missing"
  run full_run_pass::found 1111111111111111111111111111111111111111
  [[ "${status}" -ne 0 ]]
}

# Covers: gate-speed-3 R18
@test "recording and finding are one store step each" {
  instance::step() {
    echo "step $1" >>"${work}/steps"
    shift 2
    "$@"
  }
  full_run_pass::record 1111111111111111111111111111111111111111
  full_run_pass::found 1111111111111111111111111111111111111111
  [[ "$(cat "${work}/steps")" == $'step store\nstep store' ]]
}
