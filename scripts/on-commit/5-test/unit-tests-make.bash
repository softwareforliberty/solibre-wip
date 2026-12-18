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

# Builds and runs the unit tests in an obj step. The job
# count is an argument, never part of the script text: -j${JOBS} when JOBS is
# set and not empty, and otherwise a job for each processor of the container.
# Every run, a full one too, skips a program with a pass record for its build
# and the test data (lint-test-caches R8). A full run also builds the C++
# programs with coverage and checks them against gcovr.cfg's floor (the
# Makefile's TEST_ALL); a commit run leaves that pass out.
# Globals:
#   GATE_MODE, JOBS (optional)
unit_tests() {
  local image_id python=1 all=''
  image_id="$(instance::image_id)" || return
  [[ "${GATE_MODE}" != all ]] || all=1
  if ! change_touches "${PYTHON_TEST_INPUTS[@]}"; then
    python=''
    printf 'skipped: the change touches no input of the Python tests\n'
  fi
  # shellcheck disable=SC2016 # The container's shell expands these.
  trimmed_after dev_obj sh -c \
    'make "${1:--j$(nproc)}" _test TESTDIR="$(mktemp -d)" TEST_OBJ="$2" \
      SOLIBRE_IMAGE_ID="$3" PYTHON_TESTS="$4" TEST_ALL="$5"' \
    sh "${JOBS:+-j${JOBS}}" "$(gate_test_folder)" "${image_id}" "${python}" "${all}"
}

# What the tools' Python tests read, as the inputs recorder found them
# (2026-12-18): the tools and their shared test support, pytest's and
# coverage's settings, the KDL files the generators' tests parse, the bundle
# manifests, the vendor folders' get.sh, the Makefile the store's tests read
# a variable of, the image, and these scripts.
readonly PYTHON_TEST_INPUTS=(
  'tools/*' 'tests/support/*' 'pyproject.toml' 'config/*' 'src/*/*/manifest.kdl'
  'vendor/*/*/get.sh' 'Makefile' 'Dockerfile' 'docker/*' 'scripts/on-commit/lib/*'
  'scripts/on-commit/5-test/*'
)

# Runs the unit tests, in every run but a --static one; the test programs' pass
# records and PYTHON_TEST_INPUTS skip what the change can't affect.
check_unit_tests() {
  runs_unit_tests || return 0
  check 'tests' unit_tests
}
