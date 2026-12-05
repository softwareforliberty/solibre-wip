# Covers: gate-speed R9, R15; two-instances R5, R19

bats_require_minimum_version 1.5.0

# scripts/test-one sends each test it's given to the runner for its kind. The
# instance and its steps are stand-ins that record what they were asked to run.

setup() {
  # The script sets the gate's options and exit trap, which would hide a
  # failure.
  exit_trap="$(trap -p EXIT)"
  # shellcheck source=/dev/null
  source scripts/test-one
  # Back to bats' own options, which the script's would replace.
  set +u +o pipefail
  set -e
  eval "${exit_trap}"
  calls="${BATS_TEST_TMPDIR}/calls"
  # shellcheck disable=SC2329 # The script's functions call it.
  set_names() { :; }
  # shellcheck disable=SC2329
  git() { [[ "$1" != rev-parse ]] || pwd; }
  # shellcheck disable=SC2329
  instance::open() { printf 'open %s\n' "$*" >>"${calls}"; }
  # shellcheck disable=SC2329
  instance::step() { printf 'step %s\n' "$*" >>"${calls}"; }
  # shellcheck disable=SC2329
  disk_floor() { :; }
  # shellcheck disable=SC2329,SC2016 # A pattern names the container's command.
  dev_obj() {
    printf 'dev_obj %s\n' "$*" >>"${calls}"
    case "$*" in
      'make -s _print-test-programs')
        printf 'core/test_path src/org.solibre.init/core/path.c\nudev-core/test_match -\n'
        ;;
      'make -s _print-test-programs-of SRC=src/org.solibre.init/core/path.c')
        printf 'core/test_path\ncore/test_words\n'
        ;;
      'sh -c test ! -d "$1"'*' sh build/obj/tests/gate src/org.solibre.init/core/words.h')
        printf 'src/org.solibre.init/core/path.c src/org.solibre.init/core/path.cc '
        ;;
      'make -s _print-test-programs-of SRC=src/org.solibre.init/core/path.c src/org.solibre.init/core/path.cc ')
        printf 'core/test_path\n'
        ;;
      *) ;;
    esac
  }
}

# Covers: two-instances R5
@test "a run opens the checkout's instance once, before its first step" {
  run main udev-core/test_match

  [[ "$(grep -c '^open ' "${calls}")" -eq 1 ]]
  [[ "$(head -n 1 "${calls}")" == 'open command' ]]
}

# Covers: two-instances R5
@test "a run that dies on its arguments runs no test" {
  run main not-a-test

  [[ "${status}" -eq 2 ]]
  run ! grep -qE '_test-one|^step ' "${calls}"
}

@test "a test program is built and run in the gate folder" {
  run main udev-core/test_match
  [[ "${status}" -eq 0 ]]
  grep -q '^dev_obj sh -c make -s _test-one .* sh udev-core/test_match build/obj/tests/gate' \
    "${calls}"
}

@test "a source runs every test program that compiles it, each once" {
  run main src/org.solibre.init/core/path.c core/test_path
  [[ "${status}" -eq 0 ]]
  grep -q ' sh core/test_path core/test_words build/obj/tests/gate' "${calls}"
}

# Covers: shared-store R25
@test "a header runs the programs that compile the sources its units' header lists name" {
  run main src/org.solibre.init/core/words.h
  [[ "${status}" -eq 0 ]]
  grep -q ' sh core/test_path build/obj/tests/gate' "${calls}"
}

@test "a bats file runs as a plain step, as the gate's bats files do" {
  run main tests/scripts/check_mode.bats
  [[ "${status}" -eq 0 ]]
  grep -qx 'step plain -- bats tests/scripts/check_mode.bats' "${calls}"
}

@test "one bats test runs alone, by its name, anchored and escaped" {
  bats_file="${BATS_TEST_TMPDIR}/names.bats"
  printf '@test "a (b).c* [d]" {\n  true\n}\n' >"${bats_file}"
  run main "${bats_file}::a (b).c* [d]"
  [[ "${status}" -eq 0 ]]
  grep -q -F -- "step plain -- bats --filter ^a \(b\)\.c\* \[d\]$ ${bats_file}" \
    "${calls}"
}

@test "a bats test the file doesn't have fails, naming it, before any run" {
  bats_file="${BATS_TEST_TMPDIR}/names.bats"
  printf '@test "there" {\n  true\n}\n' >"${bats_file}"
  run main tests/scripts/check_mode.bats "${bats_file}::missing"
  [[ "${status}" -eq 2 ]]
  [[ "${output}" == *"no test 'missing' in ${bats_file}"* ]]
  run ! grep -q '^step ' "${calls}"
}

@test "test-one starts no container of its own, so it names none" {
  run declare -F run_name
  [[ "${status}" -ne 0 ]]
  [[ -z "${CONTAINER_TOOL+set}" ]]
}

@test "a Python test file or folder runs under pytest, quietly" {
  run main tests/pathgen tools/x/test_y.py
  [[ "${status}" -eq 0 ]]
  grep -q '^dev_obj /opt/solibre-python/bin/python -m pytest -q -p no:cacheprovider tests/pathgen tools/x/test_y.py$' \
    "${calls}"
}

@test "an unknown test program fails and says how to list them" {
  run main core/test_nope
  [[ "${status}" -eq 2 ]]
  [[ "${output}" == *'no test program core/test_nope; scripts/test-one lists them'* ]]
}

@test "a source no test program compiles fails and says so" {
  run main src/org.solibre.init/core/path.h
  [[ "${status}" -eq 2 ]]
  [[ "${output}" == *'includes src/org.solibre.init/core/path.h'* ]]
}

@test "anything else fails with the usage" {
  run main nonsense
  [[ "${status}" -eq 2 ]]
  [[ "${output}" == 'usage: scripts/test-one <test>...' ]]
}

@test "no test lists the test programs" {
  run main
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *'core/test_path src/org.solibre.init/core/path.c'* ]]
}

@test "a failing runner fails the run, after the others ran" {
  # shellcheck disable=SC2329 # The script's functions call this.
  instance::step() {
    printf 'step %s\n' "$*" >>"${calls}"
    [[ "$1" != plain ]]
  }
  run main tests/scripts/check_mode.bats tests/pathgen
  [[ "${status}" -eq 1 ]]
  grep -q pytest "${calls}"
}

@test "a run prints its start and its end with its seconds, failed or not" {
  local stamp='\[[0-9]{4}-[0-9]{2}-[0-9]{2} [0-9]{2}:[0-9]{2}:[0-9]{2}\]'

  run main tests/scripts/check_mode.bats

  [[ "${lines[0]}" =~ ^${stamp}\ start:\ scripts/test-one$ ]]
  [[ "${lines[-1]}" =~ ^${stamp}\ ok:\ scripts/test-one\ \([0-9]+\ s\)$ ]]

  # shellcheck disable=SC2329 # The script's functions call this.
  instance::step() { [[ "$1" != plain ]]; }
  run main tests/scripts/check_mode.bats

  [[ "${lines[-1]}" =~ ^${stamp}\ ==\>\ scripts/test-one\ failed\ \([0-9]+\ s\)$ ]]
}

# Covers: shared-store R34
@test "test programs end by trimming the store, after they ran" {
  run main udev-core/test_match
  [[ "${status}" -eq 0 ]]
  [[ "$(grep -n '_test-one' "${calls}" | head -n1 | cut -d: -f1)" -lt "$(grep -n 'tools.store --store /store trim$' "${calls}" | head -n1 | cut -d: -f1)" ]]
  [[ "$(grep -c 'tools.store --store /store trim$' "${calls}")" -eq 1 ]]
  grep -qx 'step store -- /opt/solibre-python/bin/python -m tools.store --store /store trim' "${calls}"
}

# Covers: shared-store R34
@test "test programs that fail still end by trimming, and the run fails" {
  # shellcheck disable=SC2329 # The script's functions call this.
  dev_obj() {
    printf 'dev_obj %s\n' "$*" >>"${calls}"
    case "$*" in
      'make -s _print-test-programs') printf 'udev-core/test_match -\n' ;;
      *_test-one*) return 1 ;;
      *) ;;
    esac
  }

  run main udev-core/test_match

  [[ "${status}" -eq 1 ]]
  grep -qx 'step store -- /opt/solibre-python/bin/python -m tools.store --store /store trim' "${calls}"
}

# Covers: shared-store R34
@test "a run of bats files and Python tests starts no trim" {
  run main tests/scripts/check_mode.bats tests/pathgen
  [[ "${status}" -eq 0 ]]
  run ! grep -q 'tools.store' "${calls}"
}
