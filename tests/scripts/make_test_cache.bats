# Covers: test-scaffolding R30, R31

# The C test programs are built into a folder that persists between runs. Each
# case copies what the Makefile reads into a scratch tree, so editing a source
# there never touches the repository.

setup() {
  work="$(mktemp -d)"
  mkdir -p "${work}/scripts"
  cp scripts/install-if-changed.sh "${work}/scripts/"
  cp -R Makefile tools config src tests "${work}/"
  tests="${work}/build/obj/tests/gate"
  program=core/test_path
  build=(make -C "${work}" _c-test-programs TESTDIR="${work}/t"
    TEST_PROGRAMS="${program}")
}

teardown() {
  rm -rf "${work}"
}

# Counts the compile commands in the output of the last run.
compiles() {
  grep -c ' -c -o ' <<<"${output}" || true
}

@test "a second build with nothing changed compiles and links nothing" {
  "${build[@]}"

  run "${build[@]}"

  [[ "${status}" -eq 0 ]]
  [[ "$(compiles)" -eq 0 ]]
  [[ "${output}" != *"-fsanitize"* ]]
}

@test "an edited source recompiles only its own object and relinks" {
  "${build[@]}"
  touch "${work}/src/org.solibre.init/core/words.c"

  run "${build[@]}"

  [[ "$(compiles)" -eq 1 ]]
  local words="${tests#"${work}/"}/${program}.objs/src/org.solibre.init/core/words.o"
  [[ "${output}" == *"-c -o ${words}"* ]]
  [[ "${output}" == *"-o build/obj/tests/gate/${program} "* ]]
}

@test "an edited header recompiles every object of the program" {
  "${build[@]}"
  objects="$(find "${tests}/${program}.objs" -name '*.o' | wc -l)"

  run "${build[@]}" -W src/org.solibre.init/core/words.h

  [[ "$(compiles)" -eq "${objects}" ]]
}

# Covers: process-identities Q2
@test "an edited shared test-support header recompiles the test program" {
  "${build[@]}"

  run "${build[@]}" -W tests/support/check.h

  [[ "$(compiles)" -ge 1 ]]
  [[ "${output}" == *"-c -o ${tests#"${work}/"}/${program}.objs/"*"test_path.o"* ]]
}

# A sandbox test program is built from the sandbox bundle alone. The case adds
# a probe that includes the helper's header and the shared test support.
# Covers: process-identities R9, Q2
sandbox_probe() {
  mkdir -p "${work}/tests/org.solibre.sandbox/core"
  printf '#include "../../../src/org.solibre.sandbox/sandbox.h"\n#include "../../support/check.h"\nint main(void) { return check_status(); }\n' \
    >"${work}/tests/org.solibre.sandbox/core/test_probe.c"
  program=sandbox-core/test_probe
  build=(make -C "${work}" _c-test-programs TESTDIR="${work}/t"
    TEST_PROGRAMS="${program}")
}

@test "an edited sandbox header recompiles a sandbox test but not an init one" {
  sandbox_probe
  "${build[@]}"

  objects="$(find "${tests}/${program}.objs" -name '*.o' | wc -l)"

  run "${build[@]}" -W src/org.solibre.sandbox/sandbox.h

  [[ "$(compiles)" -eq "${objects}" ]]
  [[ "${output}" == *"sandbox-core/test_probe.objs/"*"test_probe.o"* ]]
  [[ "${output}" != *"-DSOLIBRE_INIT_BUNDLE"* ]]
}

@test "an edited init header recompiles no sandbox test" {
  sandbox_probe
  "${build[@]}"

  run "${build[@]}" -W src/org.solibre.init/core/words.h

  [[ "$(compiles)" -eq 0 ]]
}

@test "an edited shared test-support header recompiles a sandbox test" {
  sandbox_probe
  "${build[@]}"

  objects="$(find "${tests}/${program}.objs" -name '*.o' | wc -l)"

  run "${build[@]}" -W tests/support/check.h

  [[ "$(compiles)" -eq "${objects}" ]]
}

@test "a changed compiler or flag recompiles every object of the program" {
  "${build[@]}"
  objects="$(find "${tests}/${program}.objs" -name '*.o' | wc -l)"

  run "${build[@]}" TEST_CC="gcc -DCHANGED"

  [[ "$(compiles)" -eq "${objects}" ]]
}

# Covers: test-scaffolding R30
@test "a different compiler build recompiles every object of the program" {
  real="$(command -v gcc)"
  mkdir "${work}/bin"
  # shellcheck disable=SC2016 # The stand-in's shell expands these.
  printf '#!/bin/sh\n[ "$1" != --version ] || { echo "gcc $VERSION"; exit 0; }\nexec %s "$@"\n' \
    "${real}" >"${work}/bin/gcc"
  chmod +x "${work}/bin/gcc"
  export PATH="${work}/bin:${PATH}"
  VERSION=1 "${build[@]}"
  objects="$(find "${tests}/${program}.objs" -name '*.o' | wc -l)"

  VERSION=1 run "${build[@]}"
  [[ "$(compiles)" -eq 0 ]]

  VERSION=2 run "${build[@]}"
  [[ "$(compiles)" -eq "${objects}" ]]
}

@test "a changed Mull key recompiles every object of the program" {
  "${build[@]}"
  objects="$(find "${tests}/${program}.objs" -name '*.o' | wc -l)"

  run "${build[@]}" TEST_CC_KEY=other

  [[ "$(compiles)" -eq "${objects}" ]]
}

@test "pruning zeroes the coverage counters and drops what no program owns" {
  keep=src/org.solibre.init/core
  mkdir -p "${tests}/${program}.objs/${keep}" "${tests}/core/test_gone.objs"
  touch "${tests}/${program}" "${tests}/${program}.cc" \
    "${tests}/${program}.objs/${keep}/path.o" "${tests}/${program}.objs/${keep}/path.gcno" \
    "${tests}/${program}.objs/${keep}/path.gcda" "${tests}/core/test_gone" \
    "${tests}/core/test_gone.objs/gone.o"

  run make -C "${work}" _prune-tests

  [[ "${status}" -eq 0 ]]
  [[ -e "${tests}/${program}.objs/${keep}/path.o" ]]
  [[ -e "${tests}/${program}.objs/${keep}/path.gcno" ]]
  [[ -e "${tests}/${program}.cc" ]]
  [[ ! -e "${tests}/${program}.objs/${keep}/path.gcda" ]]
  [[ ! -e "${tests}/core/test_gone" ]]
  [[ ! -e "${tests}/core/test_gone.objs" ]]
}

@test "pruning refuses a folder outside the build folder" {
  run make -C "${work}" _prune-tests TEST_OBJ=/tmp/not-ours

  [[ "${status}" -ne 0 ]]
}

# Covers: test-scaffolding R31
@test "pruning drops the objects and notes of a source the program no longer compiles" {
  "${build[@]}"
  objs="${tests}/${program}.objs"
  mkdir -p "${objs}/src/org.solibre.init/core"
  touch "${objs}/src/org.solibre.init/core/gone.o" \
    "${objs}/src/org.solibre.init/core/gone.gcno"
  kept="$(find "${objs}" -name 'path.o')"

  run make -C "${work}" _prune-tests

  [[ "${status}" -eq 0 ]]
  [[ ! -e "${objs}/src/org.solibre.init/core/gone.o" ]]
  [[ ! -e "${objs}/src/org.solibre.init/core/gone.gcno" ]]
  [[ -e "${kept}" ]]
  [[ -e "${kept%.o}.gcno" ]]
}

# Covers: test-scaffolding R31
@test "pruning refuses a folder that is not one directly under the tests folder" {
  for folder in build/obj build/obj/ build/obj/tests build/obj/tests/ \
    build/obj/tests/. build/obj/tests/./ build/obj/tests/.. build/obj/tests/gate/.. build/obj/tests/a/b \
    build/obj/tests/../kernel; do
    run make -C "${work}" _prune-tests TEST_OBJ="${folder}"
    [[ "${status}" -ne 0 ]]
  done
}

# Covers: test-scaffolding R31
@test "pruning's recipe lines stay short however many programs there are" {
  run make -C "${work}" -n _prune-tests
  [[ "${status}" -eq 0 ]]
  longest="$(awk '{ if (length($0) > m) m = length($0) } END { print m }' \
    <<<"${output}")"
  [[ "${longest}" -lt 4000 ]]
}

@test "pruning with no test folder yet succeeds" {
  run make -C "${work}" _prune-tests

  [[ "${status}" -eq 0 ]]
}

# One program only, so the run is short, which can't meet the branch floor.
one_program_run() {
  grep -v '^fail-under' gcovr.cfg >"${work}/gcovr.cfg"
  mkdir -p "${work}/t"
  make -C "${work}" _c-tests TESTDIR="${work}/t" ALL_TEST_PROGRAMS="${program}"
}

@test "the coverage report ignores counters beside the test folder" {
  mkdir -p "${work}/build/obj/tests/mull"
  printf 'not a counter file' >"${work}/build/obj/tests/mull/other.gcda"

  run one_program_run

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"branches: "* ]]
}

@test "two runs report the same coverage" {
  one_program_run >/dev/null
  run one_program_run
  first="$(grep -E '^(lines|functions|branches):' <<<"${output}")"

  run one_program_run

  [[ "${first}" == "$(grep -E '^(lines|functions|branches):' <<<"${output}")" ]]
  [[ "$(compiles)" -eq 0 ]]
}
