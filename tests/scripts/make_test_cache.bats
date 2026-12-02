# Covers: test-scaffolding R30, R31

# The C test programs are built into a folder that persists between runs. Each
# case copies what the Makefile reads into a scratch tree, so editing a source
# there never touches the repository.

# shellcheck disable=SC2016 # The stand-in compilers are scripts, whose shell expands these.
setup() {
  work="$(mktemp -d)"
  mkdir -p "${work}/scripts"
  cp scripts/install-if-changed.sh scripts/cleanup.sh "${work}/scripts/"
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

# The objects folder of the program with one object it compiles, path.o, and
# one it no longer does, gone.o, each with its notes and counters, and a
# program that no longer exists.
prune_tree() {
  keep=src/org.solibre.init/core
  mkdir -p "${tests}/${program}.objs/${keep}" "${tests}/core/test_gone.objs"
  touch "${tests}/${program}" "${tests}/${program}.cc" "${tests}/${program}.passed" \
    "${tests}/${program}.objs/${keep}/path.o" "${tests}/${program}.objs/${keep}/path.gcno" \
    "${tests}/${program}.objs/${keep}/path.gcda" "${tests}/${program}.objs/${keep}/gone.gcno" \
    "${tests}/${program}.objs/${keep}/gone.gcda" "${tests}/core/test_gone" \
    "${tests}/core/test_gone.objs/gone.o"
}

# Covers: test-scaffolding R30; gate-speed R4
@test "pruning keeps the counters and marker of a kept program, and drops what no program owns" {
  prune_tree

  run make -C "${work}" _prune-tests TEST_PROGRAMS="${program}"

  [[ "${status}" -eq 0 ]]
  [[ -e "${tests}/${program}.objs/${keep}/path.o" ]]
  [[ -e "${tests}/${program}.objs/${keep}/path.gcno" ]]
  [[ -e "${tests}/${program}.objs/${keep}/path.gcda" ]]
  [[ -e "${tests}/${program}.cc" ]]
  [[ -e "${tests}/${program}.passed" ]]
  [[ ! -e "${tests}/${program}.objs/${keep}/gone.gcno" ]]
  [[ ! -e "${tests}/${program}.objs/${keep}/gone.gcda" ]]
  [[ ! -e "${tests}/core/test_gone" ]]
  [[ ! -e "${tests}/core/test_gone.objs" ]]
}

# Covers: test-scaffolding R30; gate-speed R4
@test "pruning with TEST_ALL zeroes every coverage counter" {
  prune_tree

  run make -C "${work}" _prune-tests TEST_PROGRAMS="${program}" TEST_ALL=1

  [[ "${status}" -eq 0 ]]
  [[ -e "${tests}/${program}.objs/${keep}/path.gcno" ]]
  [[ ! -e "${tests}/${program}.objs/${keep}/path.gcda" ]]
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
@test "pruning drops the objects of a folder the program no longer compiles in, and of one below a folder it does" {
  "${build[@]}"
  objs="${tests}/${program}.objs"
  mkdir -p "${objs}/src/org.solibre.init/gone" \
    "${objs}/src/org.solibre.init/core/below"
  touch "${objs}/src/org.solibre.init/gone/old.o" \
    "${objs}/src/org.solibre.init/gone/old.gcda" \
    "${objs}/src/org.solibre.init/core/below/old.o" \
    "${objs}/src/org.solibre.init/core/below/old.gcno"
  kept="$(find "${objs}" -name 'path.o')"

  run make -C "${work}" _prune-tests

  [[ "${status}" -eq 0 ]]
  [[ ! -e "${objs}/src/org.solibre.init/gone/old.o" ]]
  [[ ! -e "${objs}/src/org.solibre.init/gone/old.gcda" ]]
  [[ ! -e "${objs}/src/org.solibre.init/core/below/old.o" ]]
  [[ ! -e "${objs}/src/org.solibre.init/core/below/old.gcno" ]]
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

# The modification time of the program's pass marker, to the nanosecond.
marked() {
  stat -c %y "${tests}/${program}.passed"
}

# Covers: gate-speed R4
@test "a program that passed isn't run again while nothing it reads changed" {
  one_program_run >/dev/null
  before="$(marked)"

  run one_program_run

  [[ "${status}" -eq 0 ]]
  [[ "$(marked)" == "${before}" ]]
  [[ "${output}" == *"branches: "* ]]
}

# Covers: gate-speed R4
@test "a program runs again when it is rebuilt" {
  one_program_run >/dev/null
  before="$(marked)"
  touch "${work}/src/org.solibre.init/core/path.c"

  run one_program_run

  [[ "${status}" -eq 0 ]]
  [[ "$(marked)" != "${before}" ]]
}

# Covers: gate-speed R4
@test "every program runs again when the test data changes" {
  one_program_run >/dev/null
  before="$(marked)"
  mkdir -p "${work}/tests/org.solibre.udev/fixtures"
  printf 'new\n' >"${work}/tests/org.solibre.udev/fixtures/new.txt"

  run one_program_run

  [[ "${status}" -eq 0 ]]
  [[ "$(marked)" != "${before}" ]]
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

# Covers: gate-speed R4
@test "with TEST_ALL every program runs again" {
  one_program_run >/dev/null
  before="$(marked)"

  TEST_ALL=1 run one_program_run

  [[ "${status}" -eq 0 ]]
  [[ "$(marked)" != "${before}" ]]
}

# Covers: gate-speed R4
@test "a program that fails loses its marker, and runs again the next time" {
  one_program_run >/dev/null
  printf '#!/bin/sh\nexit 1\n' >"${tests}/${program}"
  touch "${tests}/${program}"

  run make -C "${work}" -o "${tests}/${program}" _c-tests TESTDIR="${work}/t" \
    ALL_TEST_PROGRAMS="${program}"

  [[ "${status}" -ne 0 ]]
  [[ ! -e "${tests}/${program}.passed" ]]
}

# Covers: gate-speed R4
@test "a program that passed but has no coverage file runs again" {
  one_program_run >/dev/null
  before="$(marked)"
  rm "${tests}/${program}.cov.json"

  run one_program_run

  [[ "${status}" -eq 0 ]]
  [[ "$(marked)" != "${before}" ]]
  [[ -f "${tests}/${program}.cov.json" ]]
}

# Covers: gate-speed R4
@test "a coverage report on the same counters is printed again, not made again" {
  one_program_run >/dev/null
  printf 'kept report\n' >>"${tests}/coverage-c.txt"

  run one_program_run
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"kept report"* ]]

  TEST_ALL=1 run one_program_run
  [[ "${output}" != *"kept report"* ]]
  [[ "${output}" == *"branches: "* ]]
}

# Covers: gate-speed R4
@test "a coverage report is made again when a program ran again" {
  one_program_run >/dev/null
  printf 'kept report\n' >>"${tests}/coverage-c.txt"
  touch "${work}/src/org.solibre.init/core/path.c"

  run one_program_run

  [[ "${status}" -eq 0 ]]
  [[ "${output}" != *"kept report"* ]]
  [[ "${output}" == *"branches: "* ]]
}

# Covers: gate-speed R4
@test "a coverage report under the floor fails, and is never kept" {
  printf 'fail-under-branch = 100\n' >"${work}/gcovr.cfg"
  mkdir -p "${work}/t"
  run make -C "${work}" _c-tests TESTDIR="${work}/t" ALL_TEST_PROGRAMS="${program}"
  [[ "${status}" -ne 0 ]]
  [[ ! -e "${tests}/coverage-c.key" ]]

  run make -C "${work}" _c-tests TESTDIR="${work}/t" ALL_TEST_PROGRAMS="${program}"
  [[ "${status}" -ne 0 ]]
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

# Covers: gate-speed R9
@test "test-one builds and runs a program in its own folder, with no marker" {
  mkdir -p "${work}/t"
  one="${work}/build/obj/tests/one"

  run make -C "${work}" _test-one T="${program}" TESTDIR="${work}/t" \
    TEST_OBJ=build/obj/tests/one

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"passed: ${program}"* ]]
  [[ -x "${one}/${program}" ]]
  [[ ! -e "${one}/${program}.passed" ]]
  [[ ! -e "${tests}/${program}" ]]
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

# Covers: gate-speed R10
@test "test objects compile through ccache when a cache is given, and not otherwise" {
  mkdir -p "${tests}/core"

  run make -C "${work}" -n _c-test-programs TESTDIR="${work}/t" \
    TEST_PROGRAMS="${program}" CCACHE_DIR=/ccache
  [[ "$(grep -c '^ccache  *gcc .* -c -o ' <<<"${output}")" -gt 0 ]]
  [[ "$(grep ' -c -o ' <<<"${output}" | grep -vc '^ccache ')" -eq 0 ]]

  run env -u CCACHE_DIR make -C "${work}" -n _c-test-programs \
    TESTDIR="${work}/t" TEST_PROGRAMS="${program}"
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

# What a stand-in compiler writes beside an object it is asked to make with
# -MMD: the header list of a real one, from the quoted includes of the source,
# found beside the source or in an -I folder.
DEPS_SCRIPT='deps=""
incs=""
src=""
for argument; do
  case "${argument}" in
    -MMD) deps=1 ;;
    -I*) incs="${incs} ${argument#-I}" ;;
    *.cc) src="${argument}" ;;
  esac
done
if [ -n "${deps}" ] && [ -n "${src}" ]; then
  {
    printf "%s: %s" "${out}" "${src}"
    for header in $(sed -n "s/^#include \"\(.*\)\"/\1/p" "${src}"); do
      for folder in "$(dirname "${src}")" ${incs}; do
        [ ! -f "${folder}/${header}" ] || { printf " %s/%s" "${folder}" "${header}"; break; }
      done
    done
    echo
  } >"${out%.o}.d"
fi'

# A C++ test program is built from one bundle's layers. The case adds a probe
# to our libudev's core and a test for it, and a stand-in compiler that writes
# the file it is asked for, as the native runtime it needs is built from the
# vendor volumes, which are not here (R46).
stand_in() {
  {
    printf '#!/bin/sh\nout=""\nprevious=""\nfor argument; do\n'
    printf '  [ "${previous}" != -o ] || out="${argument}"\n'
    printf '  previous="${argument}"\ndone\n'
    printf '[ "$1" != --version ] || { echo "%s"; exit 0; }\n' "$2"
    printf '%s\n%s\n' "${DEPS_SCRIPT}" "$3"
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
  cxx_objects="${tests}/${program}.objs"
}

# Covers: gui-toolchain Q1, R46
@test "a C++ test program compiles each source of its layers with the C++ compiler" {
  cxx_probe

  run "${build[@]}"

  [[ "${status}" -eq 0 ]]
  [[ "$(compiles)" -ge 2 ]]
  [[ "${output}" == *"stand-in-cxx -DSTAND_IN"*"-c -o ${tests#"${work}/"}/${program}.objs/src/org.solibre.udev/core/probe.o "* ]]
  [[ "${output}" == *"-c -o ${tests#"${work}/"}/${program}.objs/tests/org.solibre.udev/core/test_probe.o "* ]]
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
  objects="$(find "${cxx_objects}" -name '*.o' | wc -l)"

  run "${build[@]}" -W src/org.solibre.udev/core/probe.h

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

  touch "${work}/tests/support/check.h"

  run "${build[@]}"

  [[ "$(compiles)" -eq 1 ]]
  [[ "${output}" == *"-c -o ${tests#"${work}/"}/${program}.objs/tests/org.solibre.udev/core/test_probe.o "* ]]
}

# Covers: gui-toolchain Q1
@test "the pruning keeps the header lists of the objects it keeps" {
  cxx_probe
  "${build[@]}"
  objs="${cxx_objects}/src/org.solibre.udev/core"
  touch "${objs}/gone.d"

  run make -C "${work}" _prune-tests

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
  objects="$(find "${cxx_objects}" -name '*.o' | wc -l)"

  run "${build[@]}" TEST_CXXFLAGS=-DCHANGED

  [[ "$(compiles)" -eq "${objects}" ]]
}

# Covers: gui-toolchain R46
@test "a different C++ compiler build recompiles every object of the C++ program" {
  cxx_probe
  VERSION=1 "${build[@]}"
  objects="$(find "${cxx_objects}" -name '*.o' | wc -l)"

  VERSION=1 run "${build[@]}"
  [[ "$(compiles)" -eq 0 ]]

  VERSION=2 run "${build[@]}"
  [[ "$(compiles)" -eq "${objects}" ]]
}

# Covers: gui-toolchain R46
@test "a changed Mull key recompiles every object of the C++ program" {
  cxx_probe
  "${build[@]}"
  objects="$(find "${cxx_objects}" -name '*.o' | wc -l)"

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
  merges="$(grep -o 'gcovr --root \. --add-tracefile [^>]*' <<<"${output}")"
  gcc_merge="$(grep -v gate-cov <<<"${merges}")"
  llvm_merge="$(grep gate-cov <<<"${merges}")"
  [[ "${gcc_merge}" == *"build/obj/tests/gate/core/test_path.cov.json"* ]]
  [[ "${gcc_merge}" != *"udev-core"* ]]
  [[ "${llvm_merge}" == *"build/obj/tests/gate-cov/udev-core/test_probe.cov.json"* ]]
  [[ "${llvm_merge}" != *"gate/udev-core"* ]]
  [[ "${llvm_merge}" != *"gate/core"* ]]
}

# Covers: gui-toolchain Q1
@test "the C++ coverage keeps the 80% branch floor of gcovr.cfg, as the C does" {
  cxx_dry_run

  [[ "${status}" -eq 0 ]]
  # One program's coverage isn't held to the floor; the merged report is.
  merges="$(grep -o 'gcovr --root \. --add-tracefile [^>]*' <<<"${output}")"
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

  touch "${work}/src/org.solibre.udev/core/probe.h"
  run cxx_full_run
  objects="$(find "${tests}/${program}.objs" "${tests}-cov/${program}.objs" \
    -name '*.o' | wc -l)"
  [[ "${objects}" -gt 4 ]]
  [[ "$(compiles)" -eq 4 ]]
}

# Covers: gui-toolchain R46
@test "a run of C programs alone reads no C++ coverage" {
  mkdir -p "${tests}/core"

  run make -C "${work}" -n _c-tests TESTDIR="${work}/t" \
    ALL_TEST_PROGRAMS=core/test_path

  [[ "${status}" -eq 0 ]]
  [[ "$(grep -o 'gcovr --root \. --add-tracefile [^>]*' <<<"${output}" | wc -l)" -eq 1 ]]
  [[ "${output}" != *llvm-cov* ]]
}
