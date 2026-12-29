# shellcheck shell=bash
#
# Task: builds and runs the C, C++ and Python unit tests
#
# The unit tests: the C and C++ test programs, built in the gate's folder
# and run unless a pass record holds, and the tools' Python tests.
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH
# Gate check: tests

# Builds and runs the unit tests in an obj step. The job
# count is an argument, never part of the script text: -j${JOBS} when JOBS is
# set and not empty, and otherwise a job for each processor of the container.
# Every run, a full one too, skips a program with a pass record for its build
# and the test data (lint-test-caches R8). A full run also builds the C++
# programs with coverage and checks them against gcovr.cfg's floor (the
# Makefile's TEST_ALL); a commit run leaves that pass out. In a run that
# gives turns (gate_gives_turns) that pass is a step of its own, after a turn
# for a waiting commit gate (gate_turn, heavy-turns R7).
# Globals:
#   GATE_MODE, JOBS (optional)
unit_tests() {
  local image_id python all='' together=''
  image_id="$(instance::image_id)" || return
  [[ "${GATE_MODE}" != all ]] || all=1
  gate_gives_turns || together="${all}"
  python="$(python_test_folders)"
  if [[ -z "${python}" ]]; then
    printf 'skipped: the change touches no input of the Python tests\n'
  fi
  # shellcheck disable=SC2016 # The container's shell expands these.
  # A compile the kernel killed for memory runs again, one at a time (W85).
  trimmed_after dev_obj sh scripts/lib/again-if-killed-for-memory.sh sh -c \
    'make "${1:--j$(sh scripts/lib/jobs-by-memory.sh compile)}" _test TESTDIR="$(mktemp -d)" TEST_OBJ="$2" \
      SOLIBRE_IMAGE_ID="$3" PYTHON_TESTS="$4" TEST_ALL="$5"' \
    sh "${JOBS:+-j${JOBS}}" "$(gate_test_folder)" "${image_id}" "${python}" "${together}" \
    || return
  [[ -n "${all}" && -z "${together}" ]] || return 0
  gate_turn
  # shellcheck disable=SC2016 # The container's shell expands these.
  trimmed_after dev_obj sh scripts/lib/again-if-killed-for-memory.sh sh -c \
    'make "${1:--j$(sh scripts/lib/jobs-by-memory.sh compile)}" _cxx-coverage TESTDIR="$(mktemp -d)" \
      TEST_OBJ="$2-cov" CXX_COVERAGE=1 SOLIBRE_IMAGE_ID="$3"' \
    sh "${JOBS:+-j${JOBS}}" "$(gate_test_folder)" "${image_id}"
}

# What the tools' Python tests read, as the inputs recorder found them
# (2026-12-18): the tools and their shared test support, pytest's and
# coverage's settings, the KDL files the generators' tests parse, the bundle
# manifests, the vendor folders' get.sh, the Makefile the store's tests read
# a variable of, the image, and these scripts. All but the tools themselves
# are read by every tool's tests, as far as this list knows.
readonly PYTHON_SHARED_TEST_INPUTS=(
  'tests/support/*' 'pyproject.toml' 'config/*' 'src/*/*/manifest.kdl'
  'vendor/*/*/get.sh' 'Makefile' 'Dockerfile' 'docker/*' 'scripts/on-commit/lib/*'
  'scripts/on-commit/5-test/*'
)

# Prints the test folders of the tools whose tests the change can affect, on
# one line: every tool's when it touches a shared input, else those of the
# tools it touches and of every tool that names one of them, as an import or
# a module it runs, over and over; none when it touches neither. Each tool's
# tests cover it by over 90%, so a few of them alone stay above the floor.
python_test_folders() {
  local file name tool changed
  local -A run=()
  local -a folders=()
  if change_touches "${PYTHON_SHARED_TEST_INPUTS[@]}"; then
    folders=(tools/*/tests)
    printf '%s\n' "${folders[*]}"
    return 0
  fi
  while IFS= read -r file; do
    # The gate's own scripts, which the gate logic's tests run.
    case "${file}" in
      scripts/on-commit/* | scripts/on-file-write/* | scripts/by-hand/*)
        run[gatelogic]=1
        ;;
      *) ;;
    esac
    [[ "${file}" == tools/*/* ]] || continue
    name="${file#tools/}"
    run[${name%%/*}]=1
  done < <(
    changed_files
    deleted_files
  )
  changed=1
  while ((changed == 1)) && ((${#run[@]} > 0)); do
    changed=0
    for tool in tools/*/; do
      name="${tool#tools/}"
      name="${name%/}"
      [[ -z "${run[${name}]+set}" ]] || continue
      if grep -rqE --include='*.py' \
        "tools[./]($(IFS='|' && printf '%s' "${!run[*]}"))([^a-z_]|\$)" \
        -- "${tool}"; then
        run[${name}]=1
        changed=1
      fi
    done
  done
  for tool in tools/*/tests; do
    name="${tool#tools/}"
    [[ -z "${run[${name%/tests}]+set}" ]] || folders+=("${tool}")
  done
  ((${#folders[@]} == 0)) || printf '%s\n' "${folders[*]}"
}

# Runs the unit tests, in every run but a --static one; the test programs' pass
# records and python_test_folders skip what the change can't affect.
check_unit_tests() {
  runs_unit_tests || return 0
  check 'tests' unit_tests
}
