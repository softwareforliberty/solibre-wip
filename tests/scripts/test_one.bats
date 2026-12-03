# Covers: gate-speed R9, R15

bats_require_minimum_version 1.5.0

# scripts/test-one sends each test it's given to the runner for its kind. The
# containers are stand-ins that record what they were asked to run.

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
  real_dev_obj="$(declare -f dev_obj)"
  # shellcheck disable=SC2329,SC2034 # The script's functions call it, and read IMAGE.
  set_names() { IMAGE=image; }
  # shellcheck disable=SC2329
  git() { [[ "$1" != rev-parse ]] || pwd; }
  # shellcheck disable=SC2329
  docker() { printf 'docker %s\n' "$*" >>"${calls}"; }
  # shellcheck disable=SC2329
  build_image() { printf 'build image %s\n' "${IMAGE}" >>"${calls}"; }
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
      'sh -c test ! -d "$1"'*' sh build/obj/tests/gate-'*' src/org.solibre.init/core/words.h')
        printf 'src/org.solibre.init/core/path.c src/org.solibre.init/core/path.cc '
        ;;
      'make -s _print-test-programs-of SRC=src/org.solibre.init/core/path.c src/org.solibre.init/core/path.cc ')
        printf 'core/test_path\n'
        ;;
      *) ;;
    esac
  }
}

# Covers: shared-store R47
@test "a run fills the vendor folders before its first container that mounts them, once" {
  eval "${real_dev_obj}"
  # shellcheck disable=SC2329 # dev_obj calls these.
  image_ready() { :; }
  # shellcheck disable=SC2329
  vendor_ready() { echo "fill" >>"${calls}"; }
  # shellcheck disable=SC2329
  vendor_mounts() { :; }
  # shellcheck disable=SC2329
  run_name() { echo name; }

  run main udev-core/test_match

  grep -qx fill "${calls}"
  [[ "$(grep -n '^fill$' "${calls}" | head -n1 | cut -d: -f1)" -lt "$(grep -n '^docker run' "${calls}" | head -n1 | cut -d: -f1)" ]]
}

# Covers: shared-store R47
@test "a run that dies on its arguments before any container fills nothing" {
  # shellcheck disable=SC2329
  vendor_ready() { echo "fill" >>"${calls}"; }
  # shellcheck disable=SC2329
  dev_obj() { return 0; }

  run main not-a-test

  [[ "${status}" -eq 2 ]]
  run ! grep -qx fill "${calls}"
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

@test "a bats file runs in the gate's bats container" {
  run main tests/scripts/check_mode.bats
  [[ "${status}" -eq 0 ]]
  grep -q "^docker run --rm --name myfoss-os-test-one-p$$ --network none .* image bats tests/scripts/check_mode.bats$" \
    "${calls}"
}

@test "one bats test runs alone, by its name, anchored and escaped" {
  bats_file="${BATS_TEST_TMPDIR}/names.bats"
  printf '@test "a (b).c* [d]" {\n  true\n}\n' >"${bats_file}"
  run main "${bats_file}::a (b).c* [d]"
  [[ "${status}" -eq 0 ]]
  grep -q -F -- "image bats --filter ^a \(b\)\.c\* \[d\]$ ${bats_file}" \
    "${calls}"
}

@test "a bats test the file doesn't have fails, naming it, before any run" {
  bats_file="${BATS_TEST_TMPDIR}/names.bats"
  printf '@test "there" {\n  true\n}\n' >"${bats_file}"
  run main tests/scripts/check_mode.bats "${bats_file}::missing"
  [[ "${status}" -eq 2 ]]
  [[ "${output}" == *"no test 'missing' in ${bats_file}"* ]]
  run ! grep -q 'docker run' "${calls}"
}

@test "test-one names its containers after itself" {
  [[ "$(run_name)" == "myfoss-os-test-one-p$$" ]]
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
  docker() {
    printf 'docker %s\n' "$*" >>"${calls}"
    [[ "$1" != run ]]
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
  docker() { [[ "$1" != run ]]; }
  run main tests/scripts/check_mode.bats

  [[ "${lines[-1]}" =~ ^${stamp}\ ==\>\ scripts/test-one\ failed\ \([0-9]+\ s\)$ ]]
}

# Covers: shared-store R34
@test "test programs end by trimming the store, after they ran" {
  run main udev-core/test_match
  [[ "${status}" -eq 0 ]]
  [[ "$(grep -n '_test-one' "${calls}" | head -n1 | cut -d: -f1)" -lt "$(grep -n 'tools.store --store /store trim$' "${calls}" | head -n1 | cut -d: -f1)" ]]
  [[ "$(grep -c 'tools.store --store /store trim$' "${calls}")" -eq 1 ]]
  grep -qx 'dev_obj /opt/solibre-python/bin/python -m tools.store --store /store trim' "${calls}"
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
  grep -qx 'dev_obj /opt/solibre-python/bin/python -m tools.store --store /store trim' "${calls}"
}

# Covers: shared-store R34
@test "a run of bats files and Python tests starts no trim" {
  run main tests/scripts/check_mode.bats tests/pathgen
  [[ "${status}" -eq 0 ]]
  run ! grep -q 'tools.store' "${calls}"
}
