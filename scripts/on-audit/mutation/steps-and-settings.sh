# shellcheck shell=bash
# shellcheck disable=SC2034 # The audit, which sources this file, reads them.
#
# The settings and step scripts of the C mutation check, which the audit's
# check and its comparison with the base share (mutation-scope R4): the
# minimum score, Mull's timeout and compilers, the equivalent-mutant list, and
# the text of the scripts the check's steps run. A change to this file, but
# for comment and blank lines, takes up every C test program. It holds these
# variables and nothing else, and only scripts/on-audit/audit.bash sources it.
#
# When:    the audit's C mutation tests, and by-hand/run-mutation-tests.sh.
# How:     sourced.
# Started: scripts/on-audit/audit.bash.
#
# Usage: source scripts/on-audit/mutation/steps-and-settings.sh
#
# Guides: languages/BASH

readonly MUTATION_MIN=80

# The compilers Mull's plugin needs, for the C and the C++ test programs.
readonly MULL_CC='clang-18 -fpass-plugin=/usr/lib/mull-ir-frontend-18 -g -grecord-command-line'
readonly MULL_CXX='clang++-18 -fpass-plugin=/usr/lib/mull-ir-frontend-18 -g -grecord-command-line'

# The equivalent mutants the C tests can't kill (R28), as a step sees it.
readonly EQUIVALENT_MUTANTS="/os/src/commands/org.solibre.init/tests/equivalent-mutants.txt"

# Mull's timeout for one test run, set well above the slowest program's run so
# a timeout never decides a mutant (R29).
readonly MULL_TIMEOUT_MS=30000

# The functions that both mutation scripts begin with, so the key the plan
# computes is the one the step's build uses (mutation-build-reuse R5, R6).
# `mull_plugin <compiler command>` prints the path of the Mull plugin it loads,
# `mull_tools <plugin>` prints the runner's version and the plugin's checksum,
# and `mull_key <source> <work> <tools text>` writes the config of the source
# (or the sources joined by commas) to <work>/mull.yml and prints TEST_CC_KEY:
# the hash of that config and of the tools' text. `mull_shared_key <tools
# text>` prints TEST_CC_KEY_SHARED: the hash of the config without the
# sources and of the tools' text, which keys the units no program mutates
# (mutation-speed R1). They run in the checkout.
# shellcheck disable=SC2016 # The step's shell expands these.
readonly MULL_KEY='mull_plugin() {
  printf "%s" "$1" | sed -n "s/.*-fpass-plugin=\([^ ]*\).*/\1/p"
}
mull_tools() {
  mull-runner --version
  test -z "$1" || sha256sum "$1"
}
mull_key() {
  { cat mull.yml; printf "includePaths:\n"
    printf "%s\n" "$1" | tr "," "\n" | sed "s/\./\\\\./g; s/^/  - /"; } \
    >"$2/mull.yml"
  { cat "$2/mull.yml"; printf "%s\n" "$3"; } | sha256sum | cut -d" " -f1
}
mull_shared_key() {
  { cat mull.yml; printf "%s\n" "$1"; } | sha256sum | cut -d" " -f1
}
'

# Runs in a mutation step, which sees the repository read-only, the store, the
# work volume's reports/ folder at /report and its mutants/ folder at
# /os/build/obj/tests/mull, which is empty, with a program, the source it
# tests, the compiler for its language, Mull's timeout, the minimum score, the
# equivalent-mutant list, the scorer's hash, the image id and the program's key
# from the plan (`-` when it has none), in that order: gets the program in that
# folder, either by taking the planned build from the store, which runs no
# make (mutation-build-reuse R1), or, with no key or when the take fails
# (R9), by building it with the Mull plugin through make in record mode, with
# as many jobs as Mull has workers (R2); it prints `reused` or `built` first
# and, for a reused build, `not building <program>: unchanged since it was
# built` on stderr (R12). A reused build relies on the plan step
# (PLAN_BUILDS), whose make made the reference images and the generated
# headers the program's run needs. It has Mull mutate that source only (or
# those, when the source is several joined by commas), and scores the report.
# The plugin reads the config when it compiles, so the objects are keyed on it,
# on the plugin's content and on the runner's version
# (TEST_CC_KEY). Mull mutates the whole source, so the key holds no diff. The
# program's scratch files go to a temporary folder, and its report to the
# reports/ folder, made empty first, so each run's results are fresh, and
# nothing is written to the repository. Mull runs as many workers as the step
# has processors (two-instances R27): the engine's, or four when it has more.
# The runner is the step's command (`exec`), so every process of the step ends
# with it. MULL_SCORE, in a step of its own, scores the report.
# A program that passed is not mutated again while nothing its score depends
# on changed (R12 of gate-speed): the built program, which holds its sources,
# its tests and their flags, by its store key, which a rebuild after a trim
# keeps, where its bytes, which hold the stage folder's random name, change
# (gate-speed-3 follow-up 6); the test data it reads; the config key; the
# timeout, the minimum, the source and the equivalent-mutant list; and the
# scorer. Of the test data, only what the program's own run reads counts: the
# recorder (tools/inputtrace, gate-speed-3 R27) runs the built program once,
# unmutated and apart from Mull's runs, and prints the digest of its inputs,
# which takes the place of the data in the key (R12). When the inputs are not
# known (R28), this says why on stderr, prints the key "-", looks up no record
# and mutates the program, printing the reason on a line `unknown <reason>`
# after the key's (audit-unknown-inputs R1); MULL_SCORE records nothing under
# that key (R13).
# Under any other key, MULL_SCORE records the score's lines, as the file
# `lines` of the store's record of that key (shared-store R28), when the
# program passes; on a match this prints "unchanged" and those lines, and
# otherwise "key" and the key, then mutates. Make's and Mull's output go to
# stderr, so stdout holds only the result lines.
# shellcheck disable=SC2016 # The step's shell expands these.
readonly MULL_PROGRAM="${MULL_KEY}"'set -eu
  program="$1" source="$2" cc="$3" timeout="$4" minimum="$5" list="$6"
  scorer="$7" image="$8" planned="$9"
  STORE=/store
  store() { "${VENV}/python" -m tools.store --store "${STORE}" "$@"; }
  work="$(mktemp -d)"
  plugin="$(mull_plugin "${cc}")"
  tools="$(mull_tools "${plugin}")"
  key="$(mull_key "${source}" "${work}" "${tools}")"
  shared="$(mull_shared_key "${tools}")"
  export MULL_CONFIG="${work}/mull.yml"
  obj="/os/build/obj/tests/mull"
  workers="$(nproc)"
  [ "${workers}" -le 4 ] || workers=4
  if [ "${planned}" != - ] && store take --program-key "${planned}" \
    --exe "${obj}/${program}" >&2; then
    echo reused
    echo "not building ${program}: unchanged since it was built" >&2
    built="${planned}"
  else
    echo built
    jobs="$(sh /os/scripts/lib/jobs-by-memory.sh compile)"
    [ "${jobs}" -le "${workers}" ] || jobs="${workers}"
    # One build at a time in the obj folder of the checkout: every make
    # rewrites the settings files there through the same .new names, so a
    # build in the other lane at once could take a file from under this one
    # (mutation-speed R3). The mutants of both lanes still run at once.
    flock /os/build/obj/.mutation-build.lock \
      make -C /os -s -j "${jobs}" _c-test-programs TESTDIR="${work}" \
        TEST_OBJ="${obj}" PRUNE_BEFORE_BUILD= TEST_PROGRAMS="${program}" \
        TEST_CC="${cc}" TEST_CXX="${cc}" TEST_CC_KEY="${key}" \
        TEST_CC_KEY_SHARED="${shared}" \
        TEST_MUTATED_SOURCES="$(printf "%s" "${source}" | tr "," " ")" \
        UNIT_RECORDS_IMAGE="${image}" _references >&2
    built="$(cat "${obj}/${program}.key")"
  fi
  recorded=0
  inputs="$(ASAN_OPTIONS="${ASAN_OPTIONS:+${ASAN_OPTIONS}:}detect_leaks=0" \
    "${VENV}/python" -m tools.inputtrace --root /os \
    --limit-ms "$((timeout * 3))" -- "${obj}/${program}" "${work}")" \
    || recorded=$?
  passed=- reason=
  case "${recorded}:${inputs}" in
    0:"inputs "*)
      passed="$({ printf "%s\n" "${key}" "${timeout}" "${minimum}" \
        "${source}" "${scorer}" "${inputs#inputs }" "${built}"
        cat "${list}"; } | sha256sum | cut -d" " -f1)"
      ;;
    3:"unknown "*)
      reason="${inputs#unknown }"
      ;;
    *)
      reason="recorder status ${recorded}"
      ;;
  esac
  [ -z "${reason}" ] || echo "inputs of ${program} unknown: ${reason}" >&2
  kept=
  [ "${passed}" = - ] || kept="$(store records file "${passed}" lines)"
  if [ -n "${kept}" ]; then
    echo unchanged
    cat "${kept}"
    exit 0
  fi
  echo "key ${passed}"
  [ -z "${reason}" ] || echo "unknown ${reason}"
  report="/report/$(printf "%s" "${program}" | tr / _)"
  rm -rf "${report}"
  mkdir -p "${report}"
  exec mull-runner --workers "${workers}" --timeout "${timeout}" \
    --include-not-covered --mutation-score-threshold 0 --reporters Elements \
    --report-dir "${report}" --report-name report \
    "${obj}/${program}" "${work}" >&2'

# Runs in a mutation step, once for the whole check, with the image id, the
# compiler commands for the C and the C++ programs, and then each program and
# its source: prints a line for each program, `<program> <key>` when the store
# holds that build of it, so its step can take it, and `<program> -` when it
# must be built (mutation-build-reuse R1). It writes each program's key text,
# as the program's own step computes it, and asks make for the programs'
# build commands, one run for each compiler, the way the build's make runs.
# The files it writes are in the step's own /tmp, nothing on the work volume.
# shellcheck disable=SC2016 # The step's shell expands these.
readonly PLAN_BUILDS="${MULL_KEY}"'set -eu
  image="$1" cc="$2" cxx="$3"
  shift 3
  STORE=/store
  obj="/os/build/obj/tests/mull"
  work="$(mktemp -d)"
  : >"${work}/keys"
  : >"${work}/shared"
  : >"${work}/builds"
  tools_cc="$(mull_tools "$(mull_plugin "${cc}")")"
  tools_cxx="$(mull_tools "$(mull_plugin "${cxx}")")"
  c_programs= cxx_programs=
  while [ "$#" -gt 0 ]; do
    case "$2" in
      *.cc)
        tools="${tools_cxx}"
        cxx_programs="${cxx_programs} $1"
        ;;
      *)
        tools="${tools_cc}"
        c_programs="${c_programs} $1"
        ;;
    esac
    printf "%s %s\n" "$1" "$(mull_key "$2" "${work}" "${tools}")" >>"${work}/keys"
    printf "%s %s %s\n" "$1" "$2" "$(mull_shared_key "${tools}")" >>"${work}/shared"
    shift 2
  done
  describe() {
    [ -z "$2" ] || make -C /os -s _print-test-builds TESTDIR="${work}" \
      TEST_OBJ="${obj}" PRUNE_BEFORE_BUILD= TEST_PROGRAMS="${2# }" \
      TEST_CC="$1" TEST_CXX="$1" >>"${work}/builds"
  }
  describe "${cc}" "${c_programs}"
  describe "${cxx}" "${cxx_programs}"
  "${VENV}/python" -m tools.store --store "${STORE}" plan --image "${image}" \
    --root /os --keys "${work}/keys" --shared "${work}/shared" \
    --builds "${work}/builds"'

# Runs in a scorer step, with a program, the equivalent-mutant list, the
# minimum score, the source and the key MULL_PROGRAM printed: scores the
# report that MULL_PROGRAM's run of the program wrote, and records the score's
# lines under the key when the program passes. A program that fails leaves no
# record, and none was there: the same key gave the same score.
# shellcheck disable=SC2016 # The step's shell expands these.
readonly MULL_SCORE='set -eu
  program="$1" list="$2" minimum="$3" source="$4" key="$5"
  status=0
  lines="$("${VENV}/python" /os/scripts/on-audit/mutation/score-mull-report.py score \
    "/report/$(printf "%s" "${program}" | tr / _)/report.json" "${program}" \
    "${list}" "${minimum}" "${source}")" || status=$?
  printf "%s\n" "${lines}"
  [ "${status}" -eq 0 ] || exit "${status}"
  [ "${key}" != - ] || exit 0
  STORE=/store
  scratch="$(mktemp -d)"
  printf "%s\n" "${lines}" >"${scratch}/lines"
  "${VENV}/python" -m tools.store --store "${STORE}" records pass \
    --key "${key}" --file "${scratch}/lines"
  rm -rf "${scratch}"'

# Runs in a read-only step: lists the C test programs and their sources, once
# paths.h is generated.
# shellcheck disable=SC2016 # The step's shell expands these.
readonly PRINT_PROGRAMS='set -eu
  obj="$(mktemp -d)"
  make -s _paths OBJ="${obj}" >&2
  make -s _print-test-programs OBJ="${obj}"'
