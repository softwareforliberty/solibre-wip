# Covers: test-scaffolding R30, R31; shared-store R16, R21, R22

# The C test programs are built into a folder that persists between runs, from
# units that the store holds. Each case copies what the Makefile reads into a
# scratch tree, with a store of its own, so editing a source there never
# touches the repository nor the real store.

# shellcheck disable=SC2016 # The stand-in compilers are scripts, whose shell expands these.
setup() {
  work="$(mktemp -d)"
  mkdir -p "${work}/scripts"
  cp scripts/install-if-changed.sh scripts/cleanup.sh "${work}/scripts/"
  cp -R Makefile tools config src tests "${work}/"
  export STORE="${work}/store"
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

# Counts the links in the output of the last run: the store prints a link as
# the compiler's command with -o and the program's name.
links() {
  grep -c " -o ${tests#"${work}/"}/${program} " <<<"${output}" || true
}

# Counts the units the last build made, by their key files, in a kind's folder.
units() {
  find "${tests}/${1:-core}.objs" -name '*.key' | wc -l
}

# Counts the units whose last build read the header, as their .d files say.
including() {
  grep -rlF -- "$1" "${tests}/${2:-core}.objs" --include='*.d' | wc -l
}

# Appends a declaration to a file of the scratch tree, so that the text of
# whatever includes it changes, which a touch would not.
edit() {
  printf '\n%s\n' "$2" >>"${work}/$1"
}

@test "a second build with nothing changed compiles and links nothing" {
  "${build[@]}"

  run "${build[@]}"

  [[ "${status}" -eq 0 ]]
  [[ "$(compiles)" -eq 0 ]]
  [[ "${output}" != *"-fsanitize"* ]]
}

# Covers: shared-store R22
@test "an edited source recompiles only its own object and relinks" {
  "${build[@]}"
  edit src/org.solibre.init/core/words.c "int added_for_test;"

  run "${build[@]}"

  [[ "$(compiles)" -eq 1 ]]
  local words="${tests#"${work}/"}/core.objs/src/org.solibre.init/core/words.o"
  [[ "${output}" == *"-c -o ${words}"* ]]
  [[ "$(links)" -eq 1 ]]
}

# Covers: shared-store R22
@test "a source touched without a change compiles and links nothing" {
  "${build[@]}"
  touch "${work}/src/org.solibre.init/core/words.c"

  run "${build[@]}"

  [[ "$(compiles)" -eq 0 ]]
  [[ "$(links)" -eq 0 ]]
}

# Covers: shared-store R22
@test "an edited header recompiles the objects that include it, and no others" {
  "${build[@]}"
  includes="$(including words.h)"
  [[ "${includes}" -gt 0 ]]
  [[ "${includes}" -lt "$(units)" ]]

  edit src/org.solibre.init/core/words.h "typedef int added_for_test_t;"
  run "${build[@]}"

  [[ "$(compiles)" -eq "${includes}" ]]
}

# Covers: process-identities Q2
@test "an edited shared test-support header recompiles the test program" {
  "${build[@]}"

  edit tests/support/check.h "typedef int added_for_test_t;"
  run "${build[@]}"

  [[ "$(compiles)" -ge 1 ]]
  [[ "${output}" == *"-c -o ${tests#"${work}/"}/core.objs/"*"test_path.o"* ]]
}

# A sandbox test program is built from the sandbox bundle alone. The case adds
# a probe that includes the helper's header and the shared test support.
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
  includes="$(including sandbox.h sandbox-core)"
  [[ "${includes}" -gt 0 ]]

  edit src/org.solibre.sandbox/sandbox.h "typedef int added_for_test_t;"
  run "${build[@]}"

  [[ "$(compiles)" -eq "${includes}" ]]
  [[ "${output}" == *"sandbox-core.objs/"*"test_probe.o"* ]]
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
  includes="$(including check.h sandbox-core)"
  [[ "${includes}" -gt 0 ]]

  edit tests/support/check.h "typedef int added_for_test_t;"
  run "${build[@]}"

  [[ "$(compiles)" -eq "${includes}" ]]
}

# Covers: shared-store R17
@test "a changed compiler flag recompiles every object of the program" {
  "${build[@]}"

  run "${build[@]}" TEST_CC="gcc -fno-inline"

  [[ "$(compiles)" -eq "$(units)" ]]
}

# Covers: shared-store R17
@test "a macro or include folder that changes no preprocessed text recompiles nothing" {
  "${build[@]}"

  run "${build[@]}" TEST_CC="gcc -DUNUSED_MACRO=1 -I/usr/include/x86_64-linux-gnu"

  [[ "$(compiles)" -eq 0 ]]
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

  VERSION=1 run "${build[@]}"
  [[ "$(compiles)" -eq 0 ]]

  VERSION=2 run "${build[@]}"
  [[ "$(compiles)" -eq "$(units)" ]]
}

@test "a changed Mull key recompiles every object of the program" {
  "${build[@]}"

  run "${build[@]}" TEST_CC_KEY=other

  [[ "$(compiles)" -eq "$(units)" ]]
}

# Covers: shared-store R21
@test "a second work volume on the same tree compiles and links nothing" {
  "${build[@]}"
  rm -rf "${work}/build/obj"

  run "${build[@]}"

  [[ "${status}" -eq 0 ]]
  [[ "$(compiles)" -eq 0 ]]
  [[ "$(links)" -eq 0 ]]
  [[ -x "${tests}/${program}" ]]
}

# Covers: shared-store R22
@test "an object deleted from the store compiles again, and nothing else does" {
  "${build[@]}"
  key="$(cat "${tests}/core.objs/src/org.solibre.init/core/words.key")"
  rm -r "${STORE}/objects/${key:0:2}/${key}"

  run "${build[@]}"

  [[ "${status}" -eq 0 ]]
  [[ "$(compiles)" -eq 1 ]]
  [[ "${output}" == *"core.objs/src/org.solibre.init/core/words.o"* ]]
}

# Covers: shared-store R22
@test "a program deleted from the store links again, and compiles nothing" {
  "${build[@]}"
  key="$(cat "${tests}/${program}.key")"
  rm -r "${STORE}/programs/${key:0:2}/${key}"

  run "${build[@]}"

  [[ "${status}" -eq 0 ]]
  [[ "$(compiles)" -eq 0 ]]
  [[ "$(links)" -eq 1 ]]
  [[ -x "${tests}/${program}" ]]
}

# Covers: shared-store R35
@test "a run that builds nothing marks the use of the programs it finds" {
  "${build[@]}"
  key="$(cat "${tests}/${program}.key")"
  touch -t 202001010000 "${STORE}/used/${key}"

  run "${build[@]}"

  [[ "${status}" -eq 0 ]]
  [[ -n "$(find "${STORE}/used/${key}" -newermt '1 hour ago')" ]]
}

# Covers: shared-store R16
@test "the work volume holds no object, only links and key files" {
  "${build[@]}"

  [[ -z "$(find "${work}/build/obj" -name '*.o' -o -name '*.gcno')" ]]
  [[ -L "${tests}/${program}" ]]
}

# The units' files of the kind with one source it compiles, path, and one it no
# longer does, gone, the program's files and counters, and a program that no
# longer exists.
prune_tree() {
  keep=src/org.solibre.init/core
  mkdir -p "${tests}/core.objs/${keep}" "${tests}/core/${program##*/}.counters" \
    "${tests}/core/test_gone.counters"
  touch "${tests}/${program}" "${tests}/${program}.key" "${tests}/${program}.link" \
    "${tests}/${program}.entry.d" "${tests}/${program}.passed" \
    "${tests}/core.objs/${keep}/path.key" "${tests}/core.objs/${keep}/path.d" \
    "${tests}/core.objs/${keep}/path.entry.d" "${tests}/core.objs/${keep}/gone.key" \
    "${tests}/core.objs/${keep}/gone.d" "${tests}/core/test_gone" \
    "${tests}/core/test_gone.key" "${tests}/core/test_gone.counters/x.gcda" \
    "${tests}/core/${program##*/}.counters/x.gcda" "${tests}/core.flags"
}

# Covers: test-scaffolding R30; gate-speed R4; shared-store R29
@test "pruning keeps the files of a kept program, and drops what no program owns, and every old marker and counters folder" {
  prune_tree

  run make -C "${work}" _prune-tests TEST_PROGRAMS="${program}"

  [[ "${status}" -eq 0 ]]
  [[ -e "${tests}/core.objs/${keep}/path.key" ]]
  [[ -e "${tests}/core.objs/${keep}/path.d" ]]
  [[ -e "${tests}/core.objs/${keep}/path.entry.d" ]]
  [[ -e "${tests}/core.flags" ]]
  [[ -e "${tests}/${program}.key" ]]
  [[ -e "${tests}/${program}.link" ]]
  [[ ! -e "${tests}/${program}.passed" ]]
  [[ ! -e "${tests}/core/${program##*/}.counters" ]]
  [[ ! -e "${tests}/core.objs/${keep}/gone.key" ]]
  [[ ! -e "${tests}/core.objs/${keep}/gone.d" ]]
  [[ ! -e "${tests}/core/test_gone" ]]
  [[ ! -e "${tests}/core/test_gone.key" ]]
  [[ ! -e "${tests}/core/test_gone.counters" ]]
}

# Covers: test-scaffolding R30; gate-speed R4
@test "pruning with TEST_ALL keeps the units and drops every old counters folder" {
  prune_tree

  run make -C "${work}" _prune-tests TEST_PROGRAMS="${program}" TEST_ALL=1

  [[ "${status}" -eq 0 ]]
  [[ -e "${tests}/core.objs/${keep}/path.key" ]]
  [[ ! -e "${tests}/core/${program##*/}.counters" ]]
}

# Covers: shared-store R29
@test "pruning drops the folders an earlier layout kept inside a kind's" {
  mkdir -p "${tests}/core/${program##*/}.objs/src" "${tests}/core/test_gone.objs"
  touch "${tests}/${program}"

  run make -C "${work}" _prune-tests TEST_PROGRAMS="${program}"

  [[ "${status}" -eq 0 ]]
  [[ ! -e "${tests}/core/${program##*/}.objs" ]]
  [[ ! -e "${tests}/core/test_gone.objs" ]]
  [[ -e "${tests}/${program}" ]]
}

# Covers: shared-store R25, R29
@test "pruning removes every folder under tests/ the layout doesn't name, and the base's other folders" {
  local obj="${work}/build/obj"
  mkdir -p "${tests}/core" "${tests}-cov/core" "${obj}/tests/mull/core" \
    "${obj}/tests/references/core" "${obj}/tests/fuzz-seeds" "${obj}/tests/one-abc123" \
    "${obj}/tests/mull-abc123" "${obj}/mull-passed-abc123/core" \
    "${obj}/mull-report-abc123" "${obj}/references-new" "${obj}/fuzz-seeds-new"
  touch "${tests}/core.flags" "${obj}/tests/mull/core.flags"

  run make -C "${work}" _prune-tests TEST_PROGRAMS="${program}"

  [[ "${status}" -eq 0 ]]
  [[ -e "${tests}/core.flags" && -d "${tests}-cov" && -e "${obj}/tests/mull/core.flags" ]]
  [[ "$(find "${obj}/tests" -mindepth 1 -maxdepth 1 -printf '%f\n' | sort | tr '\n' ' ')" == "gate gate-cov mull " ]]
  [[ ! -e "${obj}/mull-passed-abc123" && ! -e "${obj}/mull-report-abc123" ]]
  [[ ! -e "${obj}/references-new" && ! -e "${obj}/fuzz-seeds-new" ]]
}

# Covers: shared-store R25, R29
@test "pruning the coverage build's folder keeps the gate folder, and the other way round" {
  mkdir -p "${tests}/core" "${tests}-cov/core"

  run make -C "${work}" _prune-tests TEST_OBJ=build/obj/tests/gate-cov TEST_PROGRAMS="${program}"

  [[ "${status}" -eq 0 ]]
  [[ -d "${tests}" && -d "${tests}-cov" ]]
}

# Covers: shared-store R25, R29
@test "pruning drops the pass markers, coverage files and reports of the base's layout" {
  mkdir -p "${tests}/core"
  touch "${tests}/${program}.key" "${tests}/${program}.link" "${tests}/${program}.entry.d" \
    "${tests}/${program}.passed" "${tests}/${program}.cov.json" "${tests}/coverage-c.txt" \
    "${tests}/coverage-c.key" "${tests}/test-data.sum" "${tests}/core.flags"

  run make -C "${work}" _prune-tests TEST_PROGRAMS="${program}"

  [[ "${status}" -eq 0 ]]
  [[ ! -e "${tests}/${program}.passed" && ! -e "${tests}/${program}.cov.json" ]]
  [[ ! -e "${tests}/coverage-c.txt" && ! -e "${tests}/coverage-c.key" ]]
  [[ -e "${tests}/${program}.key" && -e "${tests}/${program}.link" ]]
  [[ -e "${tests}/${program}.entry.d" && -e "${tests}/test-data.sum" ]]
  [[ -e "${tests}/core.flags" ]]
}

@test "pruning refuses a folder outside the build folder" {
  run make -C "${work}" _prune-tests TEST_OBJ=/tmp/not-ours

  [[ "${status}" -ne 0 ]]
}

# Covers: test-scaffolding R31
@test "pruning drops the files of a source the kind no longer compiles" {
  "${build[@]}"
  objs="${tests}/core.objs/src/org.solibre.init/core"
  touch "${objs}/gone.key" "${objs}/gone.d" "${objs}/gone.entry.d"
  kept="${objs}/path.key"

  run make -C "${work}" _prune-tests

  [[ "${status}" -eq 0 ]]
  [[ ! -e "${objs}/gone.key" ]]
  [[ ! -e "${objs}/gone.d" ]]
  [[ ! -e "${objs}/gone.entry.d" ]]
  [[ -e "${kept}" ]]
  [[ -e "${kept%.key}.d" ]]
  [[ -e "${kept%.key}.entry.d" ]]
}

# Covers: test-scaffolding R31
@test "pruning drops the files of a folder the kind no longer compiles in, and of one below a folder it does" {
  "${build[@]}"
  objs="${tests}/core.objs/src/org.solibre.init"
  mkdir -p "${objs}/gone" "${objs}/core/below"
  touch "${objs}/gone/old.key" "${objs}/gone/old.d" "${objs}/core/below/old.key" \
    "${objs}/core/below/old.entry.d"
  kept="${objs}/core/path.key"

  run make -C "${work}" _prune-tests

  [[ "${status}" -eq 0 ]]
  [[ ! -e "${objs}/gone/old.key" ]]
  [[ ! -e "${objs}/gone/old.d" ]]
  [[ ! -e "${objs}/core/below/old.key" ]]
  [[ ! -e "${objs}/core/below/old.entry.d" ]]
  [[ -e "${kept}" ]]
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
  mkdir -p "${tests}"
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
# Each run has a scratch folder of its own, and the image id a record names.
one_program_run() {
  grep -v '^fail-under' gcovr.cfg >"${work}/gcovr.cfg"
  rm -rf "${work}/t"
  mkdir -p "${work}/t"
  make -C "${work}" _c-tests TESTDIR="${work}/t" ALL_TEST_PROGRAMS="${program}" \
    SOLIBRE_IMAGE_ID="${image_id:-image-one}"
}

# Whether the last run ran the program: its counters are in the run's folder.
ran() {
  [[ -n "$(find "${work}/t/counters" -name '*.gcda' 2>/dev/null)" ]]
}

# The opposite, as a function, since a bare `! ran` never fails a test.
not_ran() {
  ! ran
}

# The kept record files of a name, in the store.
records_named() {
  find "${STORE}/records" -name "$1" 2>/dev/null
}

@test "the coverage report ignores counters beside the test folder" {
  mkdir -p "${work}/build/obj/tests/mull"
  printf 'not a counter file' >"${work}/build/obj/tests/mull/other.gcda"

  run one_program_run

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"branches: "* ]]
}

# Covers: shared-store R23
@test "a program's counters are written in the run's counters folder and nowhere else" {
  mkdir -p "${work}/counters"

  COUNTERS="${work}/counters" run one_program_run

  [[ "${status}" -eq 0 ]]
  [[ -n "$(find "${work}/counters" -name '*.gcda')" ]]
  [[ -z "$(find "${work}/build" "${STORE}" \( -name '*.gcda' -o -name '*.counters' \))" ]]
}

# Covers: shared-store R23
@test "the counters go to the run's scratch folder when no folder is named" {
  run one_program_run

  [[ "${status}" -eq 0 ]]
  [[ -n "$(find "${work}/t/counters" -name '*.gcda')" ]]
  [[ -z "$(find "${work}/build" "${STORE}" -name '*.gcda')" ]]
}

# Covers: shared-store R23
@test "a program that passed and isn't run again writes no counters, and its report is still made" {
  one_program_run >/dev/null
  rm -rf "${work}/t/counters"

  run one_program_run

  [[ "${status}" -eq 0 ]]
  [[ ! -e "${work}/t/counters" ]]
  [[ "${output}" == *"branches: "* ]]
}

# Covers: gate-speed R4; shared-store R26
@test "a program that passed isn't run again while nothing it reads changed" {
  one_program_run >/dev/null
  ran

  run one_program_run

  [[ "${status}" -eq 0 ]]
  not_ran
  [[ "${output}" == *"branches: "* ]]
}

# Covers: gate-speed R4; shared-store R26
@test "a program runs again when it is rebuilt" {
  one_program_run >/dev/null
  edit src/org.solibre.init/core/path.c "int added_for_test;"

  run one_program_run

  [[ "${status}" -eq 0 ]]
  ran
}

# Covers: gate-speed R4; shared-store R26
@test "every program runs again when the test data changes" {
  one_program_run >/dev/null
  mkdir -p "${work}/tests/org.solibre.udev/fixtures"
  printf 'new\n' >"${work}/tests/org.solibre.udev/fixtures/new.txt"

  run one_program_run

  [[ "${status}" -eq 0 ]]
  ran
}

# Covers: shared-store R26
@test "every program runs again in a new image" {
  one_program_run >/dev/null

  image_id=image-two run one_program_run

  [[ "${status}" -eq 0 ]]
  ran
}

# Covers: shared-store R26
@test "a program that passed in another work volume isn't run here" {
  one_program_run >/dev/null
  rm -rf "${work}/build"

  run one_program_run

  [[ "${status}" -eq 0 ]]
  not_ran
  [[ "$(compiles)" -eq 0 ]]
  [[ "${output}" == *"branches: "* ]]
}

# Covers: shared-store R26
@test "a program whose record left the store runs again" {
  one_program_run >/dev/null
  rm -rf "${STORE}/records"

  run one_program_run

  [[ "${status}" -eq 0 ]]
  ran
  [[ -n "$(records_named cov.json)" ]]
}

# Covers: gate-speed R4
@test "a change to a source or a script alone leaves the test data as it was" {
  one_program_run >/dev/null
  sum="$(cat "${tests}/test-data.sum")"
  printf '# more\n' >>"${work}/tests/org.solibre.init/core/test_path.c"
  mkdir -p "${work}/tests/scripts"
  printf '# more\n' >"${work}/tests/scripts/more.bats"

  run make -C "${work}" "${tests}/test-data.sum"

  [[ "$(cat "${tests}/test-data.sum")" == "${sum}" ]]
}

# Covers: gate-speed R4; shared-store R26
@test "with TEST_ALL every program runs again" {
  one_program_run >/dev/null

  TEST_ALL=1 run one_program_run

  [[ "${status}" -eq 0 ]]
  ran
}

# Covers: gate-speed R4; shared-store R26
@test "a program that fails leaves no record, and runs again the next time" {
  printf '#include "../../support/check.h"\nint main(void) { CHECK(0); return check_status(); }\n' \
    >"${work}/tests/org.solibre.init/core/test_path.c"

  run one_program_run
  [[ "${status}" -ne 0 ]]
  [[ -z "$(find "${STORE}/records" -type f 2>/dev/null)" ]]

  run one_program_run
  [[ "${status}" -ne 0 ]]
  ran
}

# Covers: gate-speed R4; shared-store R26
@test "a coverage report on the same programs is printed again, not made again" {
  one_program_run >/dev/null
  printf 'kept report\n' >>"$(records_named coverage-c.txt)"

  run one_program_run
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"kept report"* ]]

  TEST_ALL=1 run one_program_run
  [[ "${output}" != *"kept report"* ]]
  [[ "${output}" == *"branches: "* ]]
}

# Covers: gate-speed R4; shared-store R26
@test "a coverage report is made again when a program changed" {
  one_program_run >/dev/null
  printf 'kept report\n' >>"$(records_named coverage-c.txt)"
  edit src/org.solibre.init/core/path.c "int added_for_test;"

  run one_program_run

  [[ "${status}" -eq 0 ]]
  [[ "${output}" != *"kept report"* ]]
  [[ "${output}" == *"branches: "* ]]
}

# Covers: gate-speed R4; shared-store R26
@test "a coverage report under the floor fails, and is never kept" {
  printf 'fail-under-branch = 100\n' >"${work}/gcovr.cfg"
  mkdir -p "${work}/t"
  run make -C "${work}" _c-tests TESTDIR="${work}/t" ALL_TEST_PROGRAMS="${program}" \
    SOLIBRE_IMAGE_ID=image-one
  [[ "${status}" -ne 0 ]]
  [[ -z "$(records_named coverage-c.txt)" ]]

  run make -C "${work}" _c-tests TESTDIR="${work}/t" ALL_TEST_PROGRAMS="${program}" \
    SOLIBRE_IMAGE_ID=image-one
  [[ "${status}" -ne 0 ]]
}

# The sum of the test data is written while the run's prune deletes what a run
# leaves, so the two must be ordered. Here the prune's finds start late and the
# hashing is slow, so that without the order they meet.
# Covers: shared-store R26
@test "hashing the test data waits for the prune, even when every program has a record" {
  mkdir -p "${work}/bin" "${work}/t"
  cp gcovr.cfg "${work}/gcovr.cfg"
  for tool in find sha256sum; do
    delay=1
    [[ "${tool}" == sha256sum ]] && delay=4
    printf '#!/bin/sh\nsleep %s\nexec %s "$@"\n' "${delay}" "$(command -v "${tool}")" \
      >"${work}/bin/${tool}"
    chmod +x "${work}/bin/${tool}"
  done

  run env "PATH=${work}/bin:$(printenv PATH)" make -j4 -C "${work}" _cxx-coverage \
    TEST_OBJ=build/obj/tests/gate-cov CXX_PROGRAMS_RUN= TESTDIR="${work}/t" \
    SOLIBRE_IMAGE_ID=image-one

  [[ "${output}" != *"cannot stat"* ]]
  [[ -s "${work}/build/obj/tests/gate-cov/test-data.sum" ]]
}

# Covers: shared-store R26
@test "with no image id every program runs and nothing is recorded" {
  grep -v '^fail-under' gcovr.cfg >"${work}/gcovr.cfg"
  mkdir -p "${work}/t"
  make -C "${work}" _c-tests TESTDIR="${work}/t" ALL_TEST_PROGRAMS="${program}" >/dev/null
  ran
  rm -rf "${work}/t"
  mkdir -p "${work}/t"

  run make -C "${work}" _c-tests TESTDIR="${work}/t" ALL_TEST_PROGRAMS="${program}"

  [[ "${status}" -eq 0 ]]
  ran
  [[ ! -e "${STORE}/records" ]]
}

# Covers: shared-store R26
@test "the gate folder holds no pass marker, coverage file or report" {
  one_program_run >/dev/null

  [[ -z "$(find "${tests}" -name '*.passed' -o -name '*.cov.json' -o -name 'coverage-*')" ]]
}

# Covers: gate-speed R9
@test "test-one finds the test programs that compile a source" {
  run make -s -C "${work}" _print-test-programs-of \
    SRC=tests/org.solibre.init/core/test_path.c
  [[ "${output}" == core/test_path ]]

  run make -s -C "${work}" _print-test-programs-of SRC=src/org.solibre.init/core/path.c
  [[ "${output}" == *core/test_path* ]]
  [[ "$(wc -l <<<"${output}")" -gt 1 ]]
}

# Covers: gate-speed R9; shared-store R25, R27
@test "test-one builds and runs a program in the gate folder, reading and writing no record" {
  mkdir -p "${work}/t"

  run make -C "${work}" _test-one T="${program}" TESTDIR="${work}/t" \
    TEST_OBJ=build/obj/tests/gate SOLIBRE_IMAGE_ID=image-one

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"passed: ${program}"* ]]
  [[ -L "${tests}/${program}" ]]
  [[ ! -e "${tests}/${program}.passed" ]]
  [[ ! -e "${STORE}/records" ]]
  [[ ! -e "${work}/build/obj/tests/one" ]]
}

# Covers: shared-store R27
@test "test-one runs a program that has a pass record" {
  one_program_run >/dev/null
  records="$(find "${STORE}/records" -type f | wc -l)"

  run make -C "${work}" _test-one T="${program}" TESTDIR="${work}/t" \
    TEST_OBJ=build/obj/tests/gate SOLIBRE_IMAGE_ID=image-one

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"passed: ${program}"* ]]
  [[ "$(find "${STORE}/records" -type f | wc -l)" -eq "${records}" ]]
}

# Covers: gate-speed R9
@test "test-one fails when the program fails" {
  printf '#include "../../support/check.h"\nint main(void) { CHECK(0); return check_status(); }\n' \
    >"${work}/tests/org.solibre.init/core/test_path.c"
  mkdir -p "${work}/t"

  run make -C "${work}" _test-one T="${program}" TESTDIR="${work}/t" \
    TEST_OBJ=build/obj/tests/one

  [[ "${status}" -ne 0 ]]
  [[ "${output}" != *"passed: ${program}"* ]]
}

# Covers: shared-store R24
@test "test objects compile through the store, never through ccache" {
  mkdir -p "${tests}/core"

  run make -C "${work}" -n _c-test-programs TESTDIR="${work}/t" \
    TEST_PROGRAMS="${program}" CCACHE_DIR=/ccache

  [[ "$(grep -c -- '-m tools.store --store .* compile ' <<<"${output}")" -gt 0 ]]
  [[ "${output}" != *ccache* ]]
}

@test "two runs report the same coverage" {
  one_program_run >/dev/null
  run one_program_run
  first="$(grep -E '^(lines|functions|branches):' <<<"${output}")"

  run one_program_run

  [[ "${first}" == "$(grep -E '^(lines|functions|branches):' <<<"${output}")" ]]
  [[ "$(compiles)" -eq 0 ]]
}

# What a stand-in compiler does when the store preprocesses with it: it
# prints the source and the headers its quoted includes name, found beside the
# source or in an -I folder, so a changed header changes the text, and writes
# their list where -MF says, as a real one does.
PRE_SCRIPT='if [ -n "${pre}" ]; then
  headers=""
  for header in $(sed -n "s/^#include \"\(.*\)\"/\1/p" "${src}"); do
    for folder in "$(dirname "${src}")" ${incs}; do
      [ ! -f "${folder}/${header}" ] || { headers="${headers} ${folder}/${header}"; break; }
    done
  done
  [ -z "${mf}" ] || printf "%s: %s%s\n" "${mt}" "${src}" "${headers}" >"${mf}"
  cat "${src}"
  for header in ${headers}; do cat "${header}"; done
  exit 0
fi'

# A C++ test program is built from one bundle's layers. The case adds a probe
# to our libudev's core and a test for it, and a stand-in compiler that writes
# the file it is asked for, as the native runtime it needs is built from the
# vendor volumes, which are not here (R46).
stand_in() {
  {
    printf '#!/bin/sh\nout=""\nmf=""\nmt=""\npre=""\nsrc=""\nincs=""\nprevious=""\nfor argument; do\n'
    printf '  case "${previous}" in -o) out="${argument}" ;; -MF) mf="${argument}" ;; -MT) mt="${argument}" ;; *) ;; esac\n'
    printf '  case "${argument}" in -E) pre=1 ;; -I?*) incs="${incs} ${argument#-I}" ;; *.cc) src="${argument}" ;; *) ;; esac\n'
    printf '  previous="${argument}"\ndone\n'
    printf '[ "$1" != --version ] || { echo "%s"; exit 0; }\n' "$2"
    printf '%s\n%s\n' "${PRE_SCRIPT}" "$3"
  } >"$1"
  chmod +x "$1"
}

cxx_probe() {
  local core="${work}/src/org.solibre.udev/core"
  mkdir -p "${core}" "${work}/tests/org.solibre.udev/core" "${work}/bin"
  printf 'int Probe();\n' >"${core}/probe.h"
  printf '#include "probe.h"\nint Probe() { return 0; }\n' >"${core}/probe.cc"
  printf 'int Other() { return 1; }\n' >"${core}/other.cc"
  printf '#include "core/probe.h"\n#include "../../support/check.h"\n' \
    >"${work}/tests/org.solibre.udev/core/test_probe.cc"
  printf 'int main() { return Probe(); }\n' \
    >>"${work}/tests/org.solibre.udev/core/test_probe.cc"
  stand_in "${work}/bin/stand-in-cxx" 'stand-in ${VERSION:-1}' ': >"${out}"'
  chmod +x "${work}/bin/stand-in-cxx"
  program=udev-core/test_probe
  build=(make -C "${work}" _c-test-programs TESTDIR="${work}/t"
    TEST_PROGRAMS="${program}" TEST_CXX="${work}/bin/stand-in-cxx"
    TEST_CXXFLAGS=-DSTAND_IN NATIVE_CXX_DEPS=)
  cxx_objects="${tests}/udev-core.objs"
}

# Covers: gui-toolchain Q1, R46
@test "a C++ test program compiles each source of its layers with the C++ compiler" {
  cxx_probe

  run "${build[@]}"

  [[ "${status}" -eq 0 ]]
  [[ "$(compiles)" -ge 2 ]]
  [[ "${output}" == *"stand-in-cxx -DSTAND_IN"*"-c -o ${tests#"${work}/"}/udev-core.objs/src/org.solibre.udev/core/probe.o "* ]]
  [[ "${output}" == *"-c -o ${tests#"${work}/"}/udev-core.objs/tests/org.solibre.udev/core/test_probe.o "* ]]
  [[ "${output}" == *"-o build/obj/tests/gate/${program} "* ]]
  [[ -e "${tests}/${program}" ]]
}

# Covers: gui-toolchain Q1
@test "a second C++ build with nothing changed compiles and links nothing" {
  cxx_probe
  "${build[@]}"

  run "${build[@]}"

  [[ "${status}" -eq 0 ]]
  [[ "$(compiles)" -eq 0 ]]
  [[ "${output}" != *"-DSTAND_IN"* ]]
}

# Covers: test-scaffolding R30
@test "a C++ test program relinks, and compiles nothing, when a source it linked is dropped" {
  cxx_probe
  "${build[@]}"
  rm "${work}/src/org.solibre.udev/core/other.cc"

  run "${build[@]}"

  [[ "${status}" -eq 0 ]]
  [[ "$(compiles)" -eq 0 ]]
  [[ "${output}" == *"-o build/obj/tests/gate/${program} "* ]]

  run "${build[@]}"

  [[ "$(compiles)" -eq 0 ]]
  [[ "${output}" != *"-DSTAND_IN"* ]]
}

# Covers: gui-toolchain Q1, R46
@test "an edited C++ header recompiles only the objects that include it" {
  cxx_probe
  "${build[@]}"
  objects="$(find "${cxx_objects}" -name '*.key' | wc -l)"

  edit src/org.solibre.udev/core/probe.h "int Declared();"
  run "${build[@]}"

  [[ "${objects}" -gt 2 ]]
  [[ "$(compiles)" -eq 2 ]]
  [[ "${output}" != *"/other.o src/"* ]]
}

# Covers: gui-toolchain Q1, R46
@test "an edited init header recompiles no C++ program" {
  cxx_probe
  "${build[@]}"

  run "${build[@]}" -W src/org.solibre.init/core/words.h

  [[ "$(compiles)" -eq 0 ]]
}

# Covers: gui-toolchain Q1, R46
@test "an edited shared test-support header recompiles only the test that includes it" {
  cxx_probe
  "${build[@]}"

  edit tests/support/check.h "typedef int added_for_test_t;"

  run "${build[@]}"

  [[ "$(compiles)" -eq 1 ]]
  [[ "${output}" == *"-c -o ${tests#"${work}/"}/udev-core.objs/tests/org.solibre.udev/core/test_probe.o "* ]]
}

# Covers: gui-toolchain Q1
@test "the pruning keeps the header lists of the objects it keeps" {
  cxx_probe
  "${build[@]}"
  objs="${cxx_objects}/src/org.solibre.udev/core"
  touch "${objs}/gone.d"

  run make -C "${work}" _prune-tests TEST_CXX="${work}/bin/stand-in-cxx"

  [[ "${status}" -eq 0 ]]
  [[ -e "${objs}/probe.d" ]]
  [[ ! -e "${objs}/gone.d" ]]
}

# Covers: gui-toolchain Q1
@test "the pruning runs before the first compile, so a parallel build never prunes a fresh object" {
  cxx_probe
  "${build[@]}" >/dev/null

  run "${build[@]}" -n -W src/org.solibre.udev/core/probe.h

  prune="$(grep -n -m1 -e '-exec rm' <<<"${output}" | cut -d: -f1)"
  compile="$(grep -n -m1 -e ' -c -o ' <<<"${output}" | cut -d: -f1)"
  [[ -n "${prune}" && -n "${compile}" ]]
  [[ "${prune}" -lt "${compile}" ]]
}

# Covers: gui-toolchain Q1
@test "with PRUNE_BEFORE_BUILD empty a build prunes nothing" {
  cxx_probe
  "${build[@]}" >/dev/null

  run "${build[@]}" -n -W src/org.solibre.udev/core/probe.h PRUNE_BEFORE_BUILD=

  [[ "${output}" != *"-exec rm"* ]]
  [[ "$(compiles)" -ge 1 ]]
}

# Covers: gui-toolchain Q1, R46
@test "an edited C++ header recompiles no C test program" {
  cxx_probe
  "${build[@]}" >/dev/null
  c_build=(make -C "${work}" _c-test-programs TESTDIR="${work}/t"
    TEST_PROGRAMS=core/test_path)
  "${c_build[@]}"

  run "${c_build[@]}" -W src/org.solibre.udev/core/probe.h

  [[ "$(compiles)" -eq 0 ]]
}

# Covers: gui-toolchain R46
@test "a changed C++ compiler or flag recompiles every object of the C++ program" {
  cxx_probe
  "${build[@]}"
  objects="$(find "${cxx_objects}" -name '*.key' | wc -l)"

  run "${build[@]}" TEST_CXXFLAGS="-DSTAND_IN -fchanged"

  [[ "$(compiles)" -eq "${objects}" ]]
}

# Covers: gui-toolchain R46
@test "a different C++ compiler build recompiles every object of the C++ program" {
  cxx_probe
  VERSION=1 "${build[@]}"
  objects="$(find "${cxx_objects}" -name '*.key' | wc -l)"

  VERSION=1 run "${build[@]}"
  [[ "$(compiles)" -eq 0 ]]

  VERSION=2 run "${build[@]}"
  [[ "$(compiles)" -eq "${objects}" ]]
}

# Covers: gui-toolchain R46
@test "a changed Mull key recompiles every object of the C++ program" {
  cxx_probe
  "${build[@]}"
  objects="$(find "${cxx_objects}" -name '*.key' | wc -l)"

  run "${build[@]}" TEST_CC_KEY=other

  [[ "$(compiles)" -eq "${objects}" ]]
}

# Covers: gui-toolchain R46
@test "a C++ object waits for the native runtime and its config" {
  # shellcheck disable=SC2016 # The recipe is make's.
  printf '_deps:\n\t@echo $(NATIVE_CXX_DEPS)\n' >"${work}/probe.mk"

  run make -s -C "${work}" -f Makefile -f probe.mk _deps

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"build/obj/stamps/libcxx-native"* ]]
  [[ "${output}" == *"build/obj/settings/native-cxx.cfg"* ]]
}

# Covers: gui-toolchain R46
@test "a C++ test program reads the generated paths header, and its object waits for it" {
  # shellcheck disable=SC2016 # The recipe is make's.
  printf '_probe:\n\t@echo $(call test_cppflags,udev-api/test_probe)\n\t@echo $(call test_deps,udev-api/test_probe)\n' \
    >"${work}/probe.mk"

  run make -s -C "${work}" -f Makefile -f probe.mk _probe

  [[ "${status}" -eq 0 ]]
  [[ " ${lines[0]} " == *" -Isrc/org.solibre.udev "* ]]
  [[ " ${lines[0]} " == *" -Ibuild/obj/include "* ]]
  [[ "${lines[1]}" == *"build/obj/include/solibre/paths.h"* ]]
}

# Covers: gui-toolchain R46
@test "a C++ test program is linked against libc++" {
  # shellcheck disable=SC2016 # The recipe is make's.
  printf '_link:\n\t@echo $(TEST_CXX_LINK)\n' >"${work}/probe.mk"

  run make -s -C "${work}" -f Makefile -f probe.mk _link

  [[ "${output}" == "-stdlib=libc++" ]]
}

# Covers: gui-toolchain Q1, R2, R46
@test "the sanitizer build of the C++ test programs takes the native config, the language flags and the sanitizers" {
  # shellcheck disable=SC2016 # The recipe is make's.
  printf '_flags:\n\t@echo $(TEST_CXXFLAGS)\n' >"${work}/probe.mk"

  run make -s -C "${work}" -f Makefile -f probe.mk _flags

  [[ "${status}" -eq 0 ]]
  [[ " ${output} " == *" --config="*"/build/obj/settings/native-cxx.cfg "* ]]
  [[ " ${output} " != *" -stdlib=libc++ "* ]]
  for flag in -std=c++23 -fno-exceptions -fno-rtti \
    -Wdocumentation -Werror -g -fsanitize=address,undefined \
    -fno-sanitize-recover=undefined; do
    [[ " ${output} " == *" ${flag} "* ]]
  done
  [[ " ${output} " != *" --coverage "* ]]
}

# The C++ programs run twice: under the sanitizers, and in a build of their
# own with --coverage and no sanitizer, whose counters gcovr reads against the
# floor in gcovr.cfg. A dry run prints both builds' commands.
cxx_dry_run() {
  cxx_probe
  # A dry run still writes the files that name each program's flags.
  mkdir -p "${tests}/core" "${tests}/udev-core" "${tests}-cov/udev-core"

  run make -C "${work}" -n _c-tests TESTDIR="${work}/t" NATIVE_CXX_DEPS= \
    ALL_TEST_PROGRAMS="core/test_path ${program}"
}

# Covers: gui-toolchain Q1, R46
@test "the coverage of C and C++ programs is read apart, C++ through llvm-cov" {
  cxx_dry_run

  [[ "${status}" -eq 0 ]]
  # Each program writes its coverage when it runs, the C++ ones through
  # llvm-cov; then each kind's files are merged in a report of their own.
  writes="$(grep -o 'gcovr --root [^>]*--json' <<<"${output}")"
  [[ "$(grep -c llvm-cov <<<"${writes}")" -eq 1 ]]
  [[ "$(grep -vc llvm-cov <<<"${writes}")" -eq 1 ]]
  [[ "${writes}" == *"--gcov-executable 'llvm-cov-18 gcov'"* ]]
  # Each report merges the coverage files of its own programs.
  merges="$(grep -o 'programs="[^"]*"' <<<"${output}")"
  gcc_merge="$(grep -v gate-cov <<<"${merges}")"
  llvm_merge="$(grep gate-cov <<<"${merges}")"
  [[ "${gcc_merge}" == *"build/obj/tests/gate/core/test_path"* ]]
  [[ "${gcc_merge}" != *"udev-core"* ]]
  [[ "${llvm_merge}" == *"build/obj/tests/gate-cov/udev-core/test_probe"* ]]
  [[ "${llvm_merge}" != *"gate/udev-core"* ]]
  [[ "${llvm_merge}" != *"gate/core"* ]]
}

# Covers: gui-toolchain Q1
@test "the C++ coverage keeps the 80% branch floor of gcovr.cfg, as the C does" {
  cxx_dry_run

  [[ "${status}" -eq 0 ]]
  # One program's coverage isn't held to the floor; the merged report is.
  merges="$(grep -o 'gcovr --root \. \$tracefiles[^>]*' <<<"${output}")"
  [[ "$(wc -l <<<"${merges}")" -eq 2 ]]
  [[ "${merges}" != *"--fail-under"* ]]
  [[ "$(grep -o 'gcovr --root [^>]*--json' <<<"${output}")" == *"--fail-under-branch 0"* ]]
  grep -qx 'fail-under-branch = 80' gcovr.cfg
}

# Covers: gui-toolchain Q1
@test "the C++ programs are built twice, with the sanitizers and with --coverage" {
  cxx_dry_run

  [[ "${status}" -eq 0 ]]
  sanitized="$(grep ' -c -o .*gate/udev-core' <<<"${output}")"
  covered="$(grep ' -c -o .*gate-cov/udev-core' <<<"${output}")"
  [[ "${sanitized}" == *"-fsanitize=address,undefined"* ]]
  [[ "${sanitized}" != *"--coverage"* ]]
  [[ "${covered}" == *"--coverage"* ]]
  [[ "${covered}" != *"-fsanitize"* ]]
}

# Covers: gui-toolchain Q1
@test "the sanitizer build runs every C++ program, and the coverage build runs it again" {
  cxx_dry_run

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"build/obj/tests/gate/${program} "* ]]
  [[ "${output}" == *"build/obj/tests/gate-cov/${program} "* ]]
}

# A compiler that writes an executable that does nothing, so a whole run
# works without the native runtime.
quiet_cxx() {
  stand_in "${work}/bin/quiet-cxx" quiet \
    'printf "#!/bin/sh\nexit 0\n" >"${out}"; chmod +x "${out}"'
}

# The run itself may fail (nothing was measured), so only its compiles count.
cxx_full_run() {
  mkdir -p "${work}/build/obj/settings"
  : >"${work}/build/obj/settings/native-cxx.cfg"
  make -C "${work}" _c-tests TESTDIR="${work}/t" NATIVE_CXX_DEPS= \
    TEST_CXX="${work}/bin/quiet-cxx" ALL_TEST_PROGRAMS="${program}" \
    || true
}

# Covers: gui-toolchain Q1
@test "the two C++ builds are incremental, each in its own folder" {
  cxx_probe
  quiet_cxx
  mkdir -p "${work}/t"
  cxx_full_run >/dev/null

  run cxx_full_run
  [[ "$(compiles)" -eq 0 ]]

  edit src/org.solibre.udev/core/probe.h "int Declared();"
  run cxx_full_run
  objects="$(find "${tests}/udev-core.objs" "${tests}-cov/udev-core.objs" \
    -name '*.key' | wc -l)"
  [[ "${objects}" -gt 4 ]]
  [[ "$(compiles)" -eq 4 ]]
}

# Covers: gui-toolchain R46
@test "a run of C programs alone reads no C++ coverage" {
  mkdir -p "${tests}/core"

  run make -C "${work}" -n _c-tests TESTDIR="${work}/t" \
    ALL_TEST_PROGRAMS=core/test_path

  [[ "${status}" -eq 0 ]]
  [[ "$(grep -o 'gcovr --root \. \$tracefiles' <<<"${output}" | wc -l)" -eq 1 ]]
  [[ "${output}" != *llvm-cov* ]]
}
