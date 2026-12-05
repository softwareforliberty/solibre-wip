# scripts/tidy-one runs the gate's clang-tidy, with each file's own flags and
# cache, on the C++ sources named, so a builder finds a finding in seconds
# rather than at the end of a gate run. The gate's lint is replaced by one
# that records its files, and the instance it opens by one that records that.

# Covers: two-instances R5
bats_require_minimum_version 1.5.0

setup() {
  # The gate sets its own options and exit trap, which would hide a failure.
  exit_trap="$(trap -p EXIT)"
  # shellcheck source=/dev/null
  source scripts/tidy-one
  # Back to bats' own options, which the gate's would replace.
  set +u +o pipefail
  set -e
  eval "${exit_trap}"
  # shellcheck disable=SC2329 # main calls these.
  set_names() { :; }
  # shellcheck disable=SC2329
  instance::open() { echo "open $*" >>"${BATS_TEST_TMPDIR}/opens"; }
  # shellcheck disable=SC2329
  cxx_lint() { printf 'linted %s\n' "$*"; }
}

# Covers: two-instances R5
@test "a run that fails before its lint opens no instance" {
  run main
  run main README.md
  run main src/nothing.cc

  [[ ! -e "${BATS_TEST_TMPDIR}/opens" ]]
}

# Covers: two-instances R5
@test "a lint opens the checkout's instance once, as any command does, before it runs" {
  run main src/org.solibre.toolkit/api/button.cc

  [[ "${status}" -eq 0 ]]
  [[ "$(cat "${BATS_TEST_TMPDIR}/opens")" == 'open command' ]]
}

@test "a run whose instance cannot be opened fails and lints nothing" {
  # shellcheck disable=SC2329 # main calls it.
  instance::open() { return 1; }

  run main src/org.solibre.toolkit/api/button.cc

  [[ "${status}" -eq 1 ]]
  [[ "${output}" != *linted* ]]
}

@test "with no file it prints its usage and fails" {
  run main

  [[ "${status}" -eq 2 ]]
  [[ "${output}" == 'usage: scripts/tidy-one <file.cc>...' ]]
}

@test "a file that isn't a C++ source fails and lints nothing" {
  run main src/org.solibre.toolkit/api/button.cc README.md

  [[ "${status}" -eq 2 ]]
  [[ "${output}" == "tidy-one: not a C++ source: README.md" ]]
}

@test "a file that doesn't exist fails and lints nothing" {
  run main src/nothing.cc

  [[ "${status}" -eq 2 ]]
  [[ "${output}" == "tidy-one: no file src/nothing.cc" ]]
}

@test "the sources go to the gate's lint, which gives each its program's flags" {
  run main src/org.solibre.toolkit/api/button.cc \
    src/org.solibre.desktop/core/dock_model.cc

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"linted src/org.solibre.toolkit/api/button.cc src/org.solibre.desktop/core/dock_model.cc" ]]
}

@test "a finding fails the run" {
  # shellcheck disable=SC2329 # main calls it.
  cxx_lint() {
    echo 'button.cc:74:48: error: no header'
    return 1
  }

  run main src/org.solibre.toolkit/api/button.cc

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *'button.cc:74:48: error: no header'* ]]
}
