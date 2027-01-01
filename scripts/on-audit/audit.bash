#!/usr/bin/env bash
#
# Task: runs the slow checks: kernel, QEMU smoke, history secrets
#
# Run the slow checks: the full kernel build and QEMU smoke test, and secrets
# in the git history. It runs no mutation tests: they took hours an audit, so
# scripts/by-hand/run-mutation-tests.sh runs them only when the user asks
# (mutation-on-request R1). The mutation check's functions stay here, as that
# script runs them through this file's audit_run. Its gate
# step runs scripts/on-commit/gate.bash --all, which includes duplication, complexity and
# dead Python code. It runs no vulnerability (CVE) check: their verdict changes
# without any change to the code, so scripts/by-hand/scan-dev-image-for-cves.sh
# runs them on request, as when a package is imported.
#
# The audit skips its gate step when a full-run pass for its tree is in the
# store, and runs at lower priority: its processes at a niceness 10 above its
# own and its runs at CPU weight 10, but for its timed checks, which run at
# the default priority so contention doesn't fail them (gate-speed-3 R32).
#
# The build runs in Docker through the Makefile; the smoke test needs QEMU
# on the host (brew install qemu).
#
# After the image's build and smoke test, it runs the gate's run of every
# check (gate.bash --all), which fails the audit when any check fails, so
# vibes runs this audit in place of its check-all and counts a passed audit
# as a passed check-all (vibes 0.18.0).
#
# Audit: runs-check
# Guides: build/Make data/TOML data/YAML languages/BASH languages/C
# Guides: languages/C++ languages/Python languages/SH tools/Docker
# No guide: config/boot.cmdline config/kernel.config docker/requirements.txt
# No guide: docker/instance/capabilities docker/instance/step-log
# No guide: *.bats *.kdl *.md *.txt *.asc src/commands/net.landley.toybox/config
# No guide: libudev.map *.quirks .clang-tidy .clang-format
# No guide: src/commands/org.gnu.bash/termcap src/commands/org.gnu.bash/profile
# No guide: *.png *.ppm src/*/*/tests/*fuzz/corpus/*
# No guide: *.svg *.pam *.awk *.csv
# (The profile is still linted and formatted as Bash: shell_files adds it.)

set -euo pipefail

# shellcheck source=scripts/lib/step-timing-and-reports.sh
source "${BASH_SOURCE[0]%/*}/../lib/step-timing-and-reports.sh"
# shellcheck source=scripts/lib/instance/instance.bash
source "${BASH_SOURCE[0]%/*}/../lib/instance/instance.bash"
# shellcheck source=scripts/lib/passed-full-run-record.sh
source "${BASH_SOURCE[0]%/*}/../lib/passed-full-run-record.sh"
# shellcheck source=scripts/lib/checkout-times.sh
source "${BASH_SOURCE[0]%/*}/../lib/checkout-times.sh"
# shellcheck source=scripts/lib/run-at-parent-priority.sh
source "${BASH_SOURCE[0]%/*}/../lib/run-at-parent-priority.sh"
# shellcheck source=scripts/lib/heavy-turn.sh
source "${BASH_SOURCE[0]%/*}/../lib/heavy-turn.sh"
# shellcheck source=scripts/on-audit/mutation/steps-and-settings.sh
source "${BASH_SOURCE[0]%/*}/../on-audit/mutation/steps-and-settings.sh"

# The folder of these scripts, absolute, for the helpers this file runs.
SCRIPTS_DIR="$(cd -- "${BASH_SOURCE[0]%/*}/.." && pwd)"
readonly SCRIPTS_DIR

# The command line of Instance, which the timed checks run their steps
# through. The tests name their own.
INSTANCE_CLI="${INSTANCE_CLI:-${SCRIPTS_DIR}/instance}"

# The run's scratch folder and the traps that remove it (shared-store R4).
cleanup_init

readonly VENV="/opt/solibre-python/bin"
# Where every step that sees the store mounts it.
readonly STORE='/store'
readonly BASE_BRANCH="master"

# The audit runs its body at a niceness this far above its own and its runs at
# this CPU weight, but for its timed checks, which run at the default weight
# and the front's niceness (gate-speed-3 R21, R22, R32).
readonly AUDIT_NICENESS=10
readonly AUDIT_CPU_WEIGHT=10
readonly DEFAULT_CPU_WEIGHT=100

# Holds the result lines of the check running, which `check` prints after its
# status; `main` makes the file.
RESULTS=""

# The file of each check's seconds in the last run that ran them all
# (checks_left); audit_run names it. A script that runs check without
# audit_run, such as scripts/by-hand/scan-dev-image-for-cves.sh, keeps none.
CHECK_SECONDS=""

failed=()

# Runs one check between its start and end lines, printing its output only
# when it fails, the time lines of the steps inside it as they happen, and,
# after its end line, its result lines (the lines it appended to RESULTS),
# indented. It keeps its seconds in step_seconds.
check() {
  # Other checkouts' gates take a turn between checks (heavy-turns R2),
  # unless the checks left took less than a turn's time last run (R10).
  heavy_turn::maybe audit "$(checks_left "$1")"
  : >"${RESULTS}"
  step::run "$@" || failed+=("$1")
  [[ -z "${CHECK_SECONDS}" ]] \
    || printf '%s\t%s\n' "${step_seconds[$1]:-0}" "$1" >>"${CHECK_SECONDS}.new"
  sed -e 's/^/  /' "${RESULTS}"
}

# Prints the seconds the check named and those after it took in the last run
# that ran them all, from CHECK_SECONDS; nothing when it has no such run.
# Arguments:
#   The check's name.
checks_left() {
  awk -F '\t' -v name="$1" '$2 == name { on = 1 } on { sum += $1 }
    END { if (on) print sum }' "${CHECK_SECONDS}" 2>/dev/null || true
}

# Keeps this run's seconds of each check for the next run's checks_left,
# when every check ran: a run cut short would leave out its last checks.
keep_check_seconds() {
  [[ -s "${CHECK_SECONDS}.new" ]] || return 0
  mv -- "${CHECK_SECONDS}.new" "${CHECK_SECONDS}" 2>/dev/null || true
}

# Runs scripts/image-build/build-dev-image.sh, the one thing that builds an
# image; a seam for the tests.
image_builder() {
  sh "${SCRIPTS_DIR}/image-build/build-dev-image.sh" "$@"
}

# Refuses to go on when the host disk is under the floor, before anything
# starts a step (shared-store R1). Docker's disk is measured in a running
# instance (two-instances R37), so before the first one runs the host's alone.
# Globals:
#   SCRIPTS_DIR
disk_floor() {
  sh "${SCRIPTS_DIR}/during-make/any-refuse-when-disk-nearly-full.sh"
}

# Starts a run of the audit or of a by-hand script that sources it: the floor, then
# the instance, opened the way the arguments say (instance::open's), then the
# run's cleanup, which gives back what only the audit makes: the file the disk
# manifest check changes (shared-store R4, R9). The checks run in subshells, so
# this is registered here, not where it is made. It makes the file the checks
# append their result lines to.
# Globals:
#   CLEANUP_DIR, PATHS_BACKUP, RESULTS (set)
# Arguments:
#   What instance::open takes: run --audit, or command.
start_run() {
  disk_floor || script_fail 'the disk is nearly full: see the line above' "$?"
  instance::open "$@" || exit
  RESULTS="${CLEANUP_DIR}/results"
  : >"${RESULTS}"
  PATHS_BACKUP="${CLEANUP_DIR}/paths.kdl"
  cleanup_call restore_paths
}

# Runs a command in a plain step of the audit's run, with the repository at
# /os and no network.
dev() {
  instance::step plain -- "$@"
}

# Prints the folder, in the build tree, of the gate's test programs, as the
# step sees it: the Makefile's GATE_FOLDER, which the gate's gate_test_folder
# (scripts/on-commit/lib/run.bash) names too.
gate_folder() {
  printf '/os/build/obj/tests/gate\n'
}

# Runs a command in a read-only step, offline, with the repository at /os:
# every capability dropped but the nine the mutated code needs, and no new
# privileges.
read_only() {
  instance::step read-only -- "$@"
}

# R17: our libudev imports only what it may, checked on the library the build
# made, in a make step with the build tree and the vendor folders its stamps
# read.
udev_imports() {
  instance::step make -- make -s _udev-imports
}

# R5, R6: each helper imports only what its job needs, checked on the programs
# the build made, in a make step.
helper_imports() {
  instance::step make -- make -s _device-helper-imports \
    _process-helper-imports
}

# Lints the files of gui-check and of the display core that need the target's
# libraries (Q1): the Makefile's goals run the C++ linter with the flags `make
# build` compiles them with and Cppcheck with its include folders, in a make
# step, whose vendor folders hold the libraries' headers, with the tidy cache,
# so a source found clean before with the same inputs is skipped. The gate
# can't compile these files.
cxx_edges() {
  instance::step make --tidy --env TIDY_CACHE=/tidy-cache -- \
    make -s _lint-gui-check _lint-display
}

# Runs the fuzz check (fuzz-memory): tools/fuzzcheck builds the Makefile's
# harnesses, explores those whose pass key changed and replays the rest, and
# merges what it finds into the store's fuzz corpora. It is one make step,
# which has the store writable and the vendor folders the native C++ runtime's
# stamps read; the step doesn't inherit the environment, so each fuzz setting
# that is set and not empty goes in by --env (R8). The commit audited is the
# short hash, read here since a child worktree's .git names a folder the step
# can't see. The runner's result lines, one for each harness, are the check's.
# Globals:
#   FUZZ_ALL, FUZZ_BUDGET, FUZZ_TIME (optional), the runner's settings
fuzz() {
  local env=() name commit
  for name in FUZZ_ALL FUZZ_BUDGET FUZZ_TIME; do
    [[ -z "${!name:-}" ]] || env+=(--env "${name}=${!name}")
  done
  commit="$(git rev-parse --short=12 HEAD)" || return
  instance::step make ${env[@]+"${env[@]}"} -- "${VENV}/python" -m tools.fuzzcheck \
    --store "${STORE}" --commit "${commit}" >>"${RESULTS}"
}

# Runs the text area measurements (text-editor Q3): two native programs,
# built together in one make step with the store and the vendor folders the
# native libraries' stamps read, then each run on its own after its own quiet
# wait. Each prints its figures and fails when one is over its limit, so their
# lines are the check's results. text-app-speed runs whatever text-area-speed
# gives, and the check fails when either fails (steadier-speed-checks R4).
text_area_speed() {
  local status=0
  build_for_timing _text-area-speed-build || return
  timed_run text-area-speed _text-area-speed || status=1
  timed_run text-app-speed _text-app-speed || status=1
  return "${status}"
}

# Runs the sheet measurement (spreadsheet Q3), as the text area's: a native
# program that prints each figure and fails when one is over its limit.
sheet_speed() {
  build_for_timing _sheet-speed-build || return
  timed_run sheet-speed _sheet-speed
}

# Runs the slider drag measurement (canvas-slider Q1), as the sheet's.
slider_speed() {
  build_for_timing _slider-speed-build || return
  timed_run slider-speed _slider-speed
}

# Runs the measurement of the controls whose state the app holds
# (controls-state-in-app-part-1 Q1, Q2), as the sheet's.
controls_speed() {
  build_for_timing _controls-speed-build || return
  timed_run controls-speed _controls-speed
}

# Runs the image pieces measurement (canvas-slider Q2), as the sheet's.
image_pieces_speed() {
  build_for_timing _image-pieces-speed-build || return
  timed_run image-pieces-speed _image-pieces-speed
}

# Runs one timed program's make goal after a quiet wait, at the front's
# priority, its lines going to the results. A figure over its limit comes
# from another run's load as often as from a slow change, so a failed run is
# run again once the engine is quiet, and the second run decides; the first
# run's lines and the engine's busy share at its end stay in the results
# (steadier-speed-checks R1, R3).
# Arguments:
#   The program's name, and the make goal that runs it.
timed_run() {
  local program="$1" goal="$2" status=0 busy
  quiet_wait "${program}"
  at_start_priority "${INSTANCE_CLI}" step make -- make -s "${goal}" \
    >>"${RESULTS}" || status=$?
  ((status != 0)) || return 0
  busy="$(busy_share)"
  if [[ "${busy}" == unknown ]]; then
    printf '%s failed with the engine busy unknown; run again once it is quiet\n' \
      "${program}" >>"${RESULTS}"
  else
    printf '%s failed with the engine %s%% busy; run again once it is quiet\n' \
      "${program}" "${busy}" >>"${RESULTS}"
  fi
  quiet_wait "${program}"
  at_start_priority "${INSTANCE_CLI}" step make -- make -s "${goal}" \
    >>"${RESULTS}"
}

# Prints the engine's busy share now, one sample of 2 s, as a whole percent,
# or `unknown` when the probe can't take it.
busy_share() {
  local busy
  busy="$(read_only bash scripts/lib/engine-busy.bash sample 2>/dev/null)" \
    || busy=unknown
  [[ "${busy}" =~ ^[0-9]+$ ]] || busy=unknown
  printf '%s\n' "${busy}"
}

# Waits until the engine is quiet, two samples in a row under 15% busy, for at
# most QUIET_WAIT_SECONDS (120 when unset or anything but digits): past that
# it goes on, as a check that waits forever is worse than one that runs under
# load. Appends one wait line to the results, whatever came of the wait
# (steadier-speed-checks R1, R2).
# Arguments:
#   The program's name.
quiet_wait() {
  local program="$1" seconds="${QUIET_WAIT_SECONDS:-}" result state busy elapsed
  [[ "${seconds}" =~ ^[0-9]+$ ]] || seconds=120
  result="$(read_only bash scripts/lib/engine-busy.bash wait "${seconds}" \
    2>/dev/null)" || result=unknown
  read -r state busy elapsed <<<"${result##*$'\n'}"
  case "${state}" in
    quiet)
      printf '%s: engine %s%% busy after %s s; measuring\n' \
        "${program}" "${busy}" "${elapsed}" >>"${RESULTS}"
      ;;
    timed-out)
      printf '%s: engine still %s%% busy after %s s; measuring anyway\n' \
        "${program}" "${busy}" "${elapsed}" >>"${RESULTS}"
      ;;
    *)
      printf '%s: engine busy unknown; measuring\n' \
        "${program}" >>"${RESULTS}"
      ;;
  esac
}

# Builds a timed check's program with a job for each processor, at the
# audit's own priority, so only its run takes the timed check's.
# Arguments:
#   The make goal that builds it.
build_for_timing() {
  # shellcheck disable=SC2016 # The step's shell expands it.
  instance::step make -- sh -c 'make -s -j "$(sh scripts/lib/jobs-by-memory.sh compile)" "$1"' sh "$1"
}

# Runs a command at the front's priority and the default CPU weight, for a
# timed check (gate-speed-3 R32): the run's weight is the default while the
# command runs and the audit's again after it, whatever its status. Only the
# command's stdout is the caller's.
# Arguments:
#   The command and its arguments.
# Returns:
#   The command's status, or 1 when a weight can't be set.
at_start_priority() {
  local status=0
  instance::run_weight "${DEFAULT_CPU_WEIGHT}" || return 1
  start_priority::run "$@" || status=$?
  instance::run_weight "${AUDIT_CPU_WEIGHT}" || ((status != 0)) || status=1
  return "${status}"
}

# R13: a second build, with nothing changed, runs no step of musl, Bash,
# toybox, the kernel headers or the image. Prints the log when it fails.
no_change_build() {
  local log status=0
  log="$(mktemp "${CLEANUP_DIR}/build.XXXXXX")"
  make build >"${log}" 2>&1 || status=$?
  if ((status == 0)); then
    scripts/on-commit/1-rules/lib/check-lines.sh build-steps "${log}" || status=$?
  else
    cat -- "${log}"
  fi
  rm -f -- "${log}"
  return "${status}"
}

# Builds the image for linux/amd64, whatever the host's architecture, on the
# host with the dev image, then has the shared instance publish its root file
# system into the store at amd64/<h>/, once per <h> (R10, two-instances R38).
build_amd64_image() {
  image_builder --amd64 --quiet >/dev/null || return 1
  instance::publish_rootfs "${INSTANCE_H}"
}

# Puts config/paths.kdl back from the copy disk_manifest made, when it made
# one and the file differs from it; the run's cleanup calls it on every exit.
# Globals:
#   PATHS_BACKUP
restore_paths() {
  [[ -f "${PATHS_BACKUP}" ]] || return 0
  cmp -s -- "${PATHS_BACKUP}" config/paths.kdl \
    || cp -- "${PATHS_BACKUP}" config/paths.kdl
}

# Checks R20: touching every input leaves the disk image byte-for-byte
# unchanged, and changing the content of an input replaces it. A step makes
# each change: the engine's file sharing serves a file's old times and
# content for some seconds after the host changes it, so a build right after
# a change made on the host can miss it, while a step's own change is seen at
# once.
disk_manifest() {
  local before
  before="$(sha256sum build/solibre.img)"
  dev touch build/bzImage build/initramfs.cpio \
    config/paths.kdl config/boot.cmdline \
    scripts/during-make/disk-build-gpt-image.sh || return 1
  make build >/dev/null
  if [[ "$(sha256sum build/solibre.img)" != "${before}" ]]; then
    echo "build/solibre.img changed after touching its inputs"
    return 1
  fi
  # The run's cleanup restores the file from this copy on every exit,
  # including an interrupt (main registers restore_paths); the copy goes with
  # CLEANUP_DIR.
  cp config/paths.kdl "${PATHS_BACKUP}" || return 1
  dev sh -c "printf '// audit\\n' >>config/paths.kdl" \
    || return 1
  local log status=0
  log="$(mktemp "${CLEANUP_DIR}/build.XXXXXX")"
  make build >"${log}" 2>&1 || status=$?
  instance::step plain --stdin -- sh -c 'cat >config/paths.kdl' \
    <"${PATHS_BACKUP}" || return 1
  if [[ "$(sha256sum build/solibre.img)" == "${before}" ]]; then
    echo "build/solibre.img was not replaced after an input changed" \
      "(make build exited ${status}; its output follows)"
    cat -- "${log}"
    return 1
  fi
  make build >/dev/null
}

# Dry-runs every standard target, so one whose prerequisites no longer
# resolve fails.
make_targets() {
  local target
  for target in all check docs clean; do
    dev make --dry-run --always-make "${target}" >/dev/null || return 1
  done
}

# Runs each of our libudev's test programs as the non-root identity (Q3, R25):
# the script of the step takes the folder of the programs the gate built
# and their names, gives each program a folder of its own to write in and one
# for the coverage counters it would otherwise write beside itself, and runs
# them all before it fails.
# shellcheck disable=SC2016 # The step's shell expands these.
readonly DISPLAY_TESTS='folder="$1"
  shift
  status=0
  for program in "$@"; do
    GCOV_PREFIX="$(mktemp -d)" "${folder}/${program}" "$(mktemp -d)" || status=1
  done
  exit "${status}"'

# The step's script for the process helper's real-process programs: each
# runs as an unprivileged user (65534) holding only CAP_SETUID and CAP_SETGID,
# as permitted, effective and ambient capabilities, which is what the helper
# holds when it starts its children. The folder, then the programs.
# shellcheck disable=SC2016 # The step's shell expands these.
readonly HELPER_PROCESS_TESTS='folder="$1"
  shift
  status=0
  for program in "$@"; do
    scratch="$(mktemp -d)"
    chmod 777 "${scratch}"
    setpriv --reuid=65534 --regid=65534 --clear-groups \
      --bounding-set=-all,+setuid,+setgid --inh-caps=-all,+setuid,+setgid \
      --ambient-caps=-all,+setuid,+setgid \
      "${folder}/${program}" "${scratch}" || status=1
  done
  exit "${status}"'

# Prints the C test programs and their sources, PRINT_PROGRAMS' listing,
# made once a run and kept in the run's scratch folder: the tree an audit
# checks holds still while it runs, and each check runs in a subshell of its
# own, so a variable would not keep it.
# Globals:
#   CLEANUP_DIR
test_program_listing() {
  local listing_file="${CLEANUP_DIR}/test-programs"
  if [[ ! -s "${listing_file}" ]]; then
    if ! read_only sh -c "${PRINT_PROGRAMS}" >"${listing_file}.new"; then
      rm -f -- "${listing_file}.new"
      return 1
    fi
    mv -- "${listing_file}.new" "${listing_file}"
  fi
  cat -- "${listing_file}"
}

# Runs the test programs of the gate's build whose names match a pattern, in a
# step of the kind given, which runs the script given with the gate's folder and
# the programs. A failed listing fails the check and runs nothing, and so does
# a pattern that matches no program.
# Arguments:
#   The step's kind, the programs' pattern, its label in the failure line, the
#   step's script.
run_programs() {
  local step_kind="$1" pattern="$2" label="$3" script="$4" listing program
  local -a programs=()
  listing="$(test_program_listing)" || return 1
  while read -r program _; do
    # shellcheck disable=SC2053 # The pattern is a glob.
    [[ "${program}" != ${pattern} ]] || programs+=("${program}")
  done <<<"${listing}"
  if ((${#programs[@]} == 0)); then
    echo "no ${label} test program"
    return 1
  fi
  # The links in the gate's folder may name store entries that a trim has
  # removed since (the gate may have passed on an earlier run, and a trim
  # keeps the entries used last), so make the programs again: that finds or
  # rebuilds them and marks them used, leaving the folder's others alone,
  # a job for each processor.
  # shellcheck disable=SC2016 # The step's shell expands these.
  instance::step make -- sh -c 'make -s -j "$(sh scripts/lib/jobs-by-memory.sh compile)" "$@"' sh \
    _c-test-programs PRUNE_BEFORE_BUILD= "TEST_PROGRAMS=${programs[*]}" \
    || return 1
  instance::step "${step_kind}" -- sh -c "${script}" sh "$(gate_folder)" \
    "${programs[@]}"
}

# The process helper's real-process test programs (R14), run in a helper step:
# as that user, with only the capabilities the launcher needs (CAP_SETPCAP to
# limit the bounding set), offline.
process_helper_tests() {
  run_programs helper 'process-helper-process/*' process-helper-process \
    "${HELPER_PROCESS_TESTS}"
}

# What the device helper's folder test runs in: as uid 0 with only CAP_CHOWN,
# the capability the helper holds while it makes the runtime folder (R2). A
# scratch folder for each program.
# shellcheck disable=SC2016 # The step's shell expands these.
readonly DEVICE_FOLDER_TESTS='folder="$1"
  shift
  status=0
  for program in "$@"; do
    scratch="$(mktemp -d)"
    "${folder}/${program}" "${scratch}" || status=1
  done
  exit "${status}"'

# Runs the device helper's folder test programs, the gate's build of them, in a
# device step: as uid 0 with only CAP_CHOWN, offline.
device_folder_tests() {
  run_programs device 'device-helper-folder/*' device-helper-folder \
    "${DEVICE_FOLDER_TESTS}"
}

# Runs our libudev's test programs as the non-root identity, the gate's build
# of them, in a display step: every capability dropped, offline.
udev_tests_as_display() {
  run_programs display 'udev-*' libudev "${DISPLAY_TESTS}"
}

# Trims the store to its cap (shared-store R33, R34), in a store step, which
# has the store writable; SOLIBRE_STORE_CAP_GB goes in when it is set. Given
# a time in seconds since the epoch, the trim keeps every entry used since
# then.
trim_store() {
  local cap=() since=()
  [[ -z "${SOLIBRE_STORE_CAP_GB+set}" ]] \
    || cap=(--env "SOLIBRE_STORE_CAP_GB=${SOLIBRE_STORE_CAP_GB}")
  [[ -z "${1:-}" ]] || since=(--keep-since "$1")
  instance::step store ${cap[@]+"${cap[@]}"} -- \
    "${VENV}/python" -m tools.store --store "${STORE}" trim \
    ${since[@]+"${since[@]}"}
}

# Mutation-tests the C test programs the selector takes up, then trims the
# store, whatever the result (shared-store R34), and ends with the result, or the
# trim's when the tests passed. The trim keeps what the run used, so a
# whole-tree run's own trim doesn't evict the programs it built first; the
# start is taken five minutes early, in case the container's clock, which
# stamps each use, is behind this one.
# Arguments:
#   The selector: changed_programs for scripts/by-hand/run-mutation-tests.sh
#   --changed, every_program for it without.
c_mutation_tests() {
  local status=0 trim=0 began
  began=$(($(date +%s) - 300))
  mutate_c_programs "$1" || status=$?
  trim_store "${began}" || trim=$?
  ((status != 0)) || status="${trim}"
  return "${status}"
}

# The step's script for the scope: unpacks the tar on stdin (the branch
# changes, and the two build descriptions when the Makefile changed), makes
# the goal's facts about each program in a scratch build folder, then has the
# scope tool read them, the changes on its stdin and the gate's test folder
# (the first argument) for the header lists. The other arguments go to the
# tool, and the descriptions with them (mutation-scope-narrow R1).
# shellcheck disable=SC2016 # The step's shell expands these.
readonly SCOPE_PROGRAMS='set -eu
  input="$(mktemp -d)"
  tar -x -f - -C "${input}"
  obj="$(mktemp -d)"
  make -s _paths OBJ="${obj}" >&2
  make -s _print-mutation-inputs OBJ="${obj}" >"${obj}/inputs"
  folder="$1"
  shift
  if [ -f "${input}/base.desc" ]; then
    set -- "$@" --descriptions "${input}/base.desc" "${input}/branch.desc"
  fi
  exec "${VENV}/python" -m tools.mutationscope --inputs "${obj}/inputs" \
    --obj "${obj}" --header-lists "${folder}" --root /os "$@" \
    <"${input}/changes"'

# The step's script for the description (mutation-scope-narrow R1, R3): with
# the base's Makefile on stdin and the compilers of Mull's plugin as
# arguments, makes a view of the checkout, every top-level entry of /os linked
# but the Makefile, and describes every program in it twice, each side from an
# empty scratch build folder at the same path, with the settings PLAN_BUILDS'
# make uses (the description file makes the paths itself). Prints a tar of base.desc and branch.desc. Fails when a side's
# make fails, and its make output goes to stderr. The step is read-only with a
# /tmp of its own, so a recipe that starts a real build fails at its first
# write elsewhere.
# shellcheck disable=SC2016 # The step's shell expands these.
readonly DESCRIBE_PROGRAMS='set -eu
  cc="$1" cxx="$2"
  work="$(mktemp -d)"
  view="${work}/view"
  mkdir "${view}" "${work}/out"
  cat >"${work}/base.mk"
  for entry in /os/* /os/.[!.]*; do
    [ -e "${entry}" ] || [ -L "${entry}" ] || continue
    [ "${entry}" = /os/Makefile ] || ln -s "${entry}" "${view}/${entry##*/}"
  done
  describe() {
    rm -rf "${work}/obj" "${work}/obj.describe"
    mkdir -p "${work}/obj/tests/mull"
    rm -f "${view}/Makefile"
    ln -s "$1" "${view}/Makefile"
    make -C "${view}" -s -j "$(nproc)" -f Makefile \
      -f /os/scripts/on-audit/mutation/describe-test-programs.mk _print-build-descriptions \
      OBJ="${work}/obj" TEST_OBJ="${work}/obj/tests/mull" PRUNE_BEFORE_BUILD= \
      TEST_CC_KEY= TESTDIR="${work}/test" TEST_CC="${cc}" TEST_CXX="${cxx}" \
      >"${work}/out/$2"
  }
  describe "${work}/base.mk" base.desc
  describe /os/Makefile branch.desc
  tar -c -f - -C "${work}/out" base.desc branch.desc'

# Prints the base of the branch: the merge base of HEAD and the base branch.
# Returns:
#   3 with no output when there is no base (R6), 1 with git's message on any
#   other git failure (R7).
scope_base() {
  local status=0
  git rev-parse --verify --quiet "refs/heads/${BASE_BRANCH}" >/dev/null \
    || status=$?
  ((status != 1)) || return 3
  ((status == 0)) || return 1
  git merge-base HEAD "${BASE_BRANCH}" || {
    status=$?
    ((status != 1)) || return 3
    return 1
  }
}

# Succeeds when a file differs from its text at the base in more than comment
# and blank lines, or when it can't be compared (R4).
# Arguments:
#   The base, then the file.
code_changed() {
  local base="$1" path="$2" old
  [[ -f "${path}" ]] || return 0
  old="$(git show "${base}:${path}" 2>/dev/null)" || return 0
  [[ "$(code_lines <<<"${old}")" != "$(code_lines <"${path}")" ]]
}

# Succeeds for a path that takes up every program when it changes but in
# comment and blank lines: the mutation steps file and the description file
# (mutation-scope R4, mutation-scope-narrow R4).
# Arguments:
#   The base, then the path.
comment_only_change() {
  case "$2" in
    scripts/on-audit/mutation/steps-and-settings.sh | scripts/on-audit/mutation/describe-test-programs.mk)
      ! code_changed "$1" "$2"
      ;;
    *) return 1 ;;
  esac
}

# Prints its input without comment and blank lines.
code_lines() {
  grep -v -E '^[[:space:]]*(#|$)' || true
}

# Prints the branch changes against a base, as NUL-separated pairs of a status
# (A, M or D) and a path: what differs between the base and the working tree,
# with the new files not ignored, a rename as D and A. The mutation steps file
# and the description file are left out when they changed in comment and blank
# lines alone (R4).
# Arguments:
#   The base.
branch_changes() {
  local base="$1" tracked="${CLEANUP_DIR}/tracked" new="${CLEANUP_DIR}/new"
  local status path
  git diff --name-status -z --no-renames "${base}" >"${tracked}" || return 1
  git ls-files -z --others --exclude-standard >"${new}" || return 1
  while IFS= read -r -d '' status && IFS= read -r -d '' path; do
    ! comment_only_change "${base}" "${path}" || continue
    printf '%s\0%s\0' "${status}" "${path}"
  done <"${tracked}"
  while IFS= read -r -d '' path; do
    printf 'A\0%s\0' "${path}"
  done <"${new}"
}

# Runs the scope step over the tar on stdin (scope_input's), which prints the
# changed programs and at most one scope line, starting `# `.
scope_step() {
  instance::step obj --stdin -- env VENV="${VENV}" sh -c "${SCOPE_PROGRAMS}" \
    sh "$(gate_folder)" --every "${EQUIVALENT_MUTANTS#/os/}"
}

# Succeeds when the Makefile is a modified path among the branch changes, in
# the file of NUL-separated pairs given (mutation-scope-narrow R1): an added
# or deleted one has no description to compare (R3).
# Arguments:
#   The file of branch changes.
makefile_modified() {
  local status path
  while IFS= read -r -d '' status && IFS= read -r -d '' path; do
    [[ "${status}:${path}" != M:Makefile ]] || return 0
  done <"$1"
  return 1
}

# Prints a tar of the files named, in the folder given, without the host tar's
# own metadata (Instance's tracked tar leaves it out too).
# Arguments:
#   The folder, then the files.
scope_tar() {
  local -a flags=()
  if tar --version 2>/dev/null | grep -q bsdtar; then
    flags=(--no-mac-metadata --no-xattrs)
  fi
  COPYFILE_DISABLE=1 tar ${flags[@]+"${flags[@]}"} -c -f - -C "$@"
}

# Describes how every program is built under the base's Makefile and under the
# branch's, in a read-only step (R1, R3), and prints the tar of the two
# descriptions. The step's output is kept in the run's folder, for the check
# when it fails.
# Arguments:
#   The base.
# Returns:
#   1 with git's message when the base's Makefile can't be read (R5), 2 when
#   the step fails, which is R3's case.
describe_step() {
  local makefile="${CLEANUP_DIR}/base-makefile"
  git show "$1:Makefile" >"${makefile}" || return 1
  instance::step read-only --stdin -- sh -c "${DESCRIBE_PROGRAMS}" sh \
    "${MULL_CC}" "${MULL_CXX}" <"${makefile}" 2>"${CLEANUP_DIR}/describe.err" \
    || return 2
}

# Prints the scope step's input: a tar of the file `changes` (the branch
# changes) and, when the Makefile is a modified path and its describe step
# passed, `base.desc` and `branch.desc`. A failed describe step leaves them out
# (R3); git failing to read the base's Makefile fails this (R5).
# Arguments:
#   The base, then the file of branch changes.
scope_input() {
  local base="$1" changes="$2" folder="${CLEANUP_DIR}/scope-input" status=0
  local -a files=(changes)
  mkdir -p -- "${folder}"
  cp -- "${changes}" "${folder}/changes" || return 1
  if makefile_modified "${changes}"; then
    describe_step "${base}" >"${folder}/describe.tar" || status=$?
    ((status != 1)) || return 1
    if ((status == 0)) && tar -x -f "${folder}/describe.tar" -C "${folder}"; then
      files+=(base.desc branch.desc)
    fi
  fi
  scope_tar "${folder}" "${files[@]}"
}

# The selector of scripts/by-hand/run-mutation-tests.sh --changed
# (mutation-scope R1 to R7, R11; mutation-on-request R2): keeps, in the
# caller's arrays programs and sources, the programs the branch changed, in the listing's order, and
# adds the lines that go before the built line to the caller's scope_lines.
# Globals:
#   programs, sources and scope_lines (the caller's)
changed_programs() {
  local total="${#programs[@]}" base status=0 index name
  local changes="${CLEANUP_DIR}/changes" names="${CLEANUP_DIR}/scope"
  local input="${CLEANUP_DIR}/scope-input.tar" reach=()
  local kept_programs=() kept_sources=()
  base="$(scope_base)" || status=$?
  if ((status == 3)); then
    scope_lines+=("no merge base with ${BASE_BRANCH}: every program taken up")
    scope_lines+=("left out 0 of ${total} programs, unchanged on this branch")
    return 0
  fi
  ((status == 0)) || return 1
  branch_changes "${base}" >"${changes}" || return 1
  scope_input "${base}" "${changes}" >"${input}" || return 1
  scope_step <"${input}" >"${names}" 2>"${names}.err" || {
    cat -- "${names}.err" "${names}"
    return 1
  }
  for index in "${!programs[@]}"; do
    name="${programs[index]}"
    grep -q -x -F -- "${name}" "${names}" || continue
    kept_programs+=("${name}")
    kept_sources+=("${sources[index]}")
  done
  programs=("${kept_programs[@]+"${kept_programs[@]}"}")
  sources=("${kept_sources[@]+"${kept_sources[@]}"}")
  # The tool's `# ` line, the Makefile change's reach (mutation-scope-narrow
  # R2, R3), comes just before the left out line.
  mapfile -t reach < <(sed -n 's/^# //p' "${names}")
  scope_lines+=(${reach[@]+"${reach[@]}"})
  scope_lines+=("left out $((total - ${#programs[@]})) of ${total} programs, unchanged on this branch")
}

# The selector of scripts/by-hand/run-mutation-tests.sh (R13): every program,
# and no line.
every_program() {
  :
}

# Keeps, in the caller's arrays programs and sources, only the programs named in
# MUTATION_PROGRAMS (space separated), in the listing's order, when it is set
# and not empty (two-instances R47).
# Globals:
#   MUTATION_PROGRAMS (optional), programs and sources (the caller's)
limit_programs() {
  local index kept_programs=() kept_sources=()
  [[ -n "${MUTATION_PROGRAMS:-}" ]] || return 0
  for index in "${!programs[@]}"; do
    [[ " ${MUTATION_PROGRAMS} " == *" ${programs[index]} "* ]] || continue
    kept_programs+=("${programs[index]}")
    kept_sources+=("${sources[index]}")
  done
  programs=("${kept_programs[@]+"${kept_programs[@]}"}")
  sources=("${kept_sources[@]+"${kept_sources[@]}"}")
}

# Asks the store, in one step, which of the programs it holds a build of
# (mutation-build-reuse R1), and fills the caller's planned with each
# program's key, or `-` for one that must be built. When the step fails, every
# program is built (R9).
# Globals:
#   image, programs and sources (the caller's), planned (filled)
plan_builds() {
  local args=() index program key plan_out
  for index in "${!programs[@]}"; do
    args+=("${programs[index]}" "${sources[index]}")
    planned["${programs[index]}"]=-
  done
  if ! step::timed "planning builds" plan_step "${image}" "${args[@]}"; then
    echo "could not plan the builds; building every program" >&2
    return 0
  fi
  while read -r program key; do
    [[ -z "${program}" ]] || planned["${program}"]="${key}"
  done <<<"${plan_out}"
}

# Runs PLAN_BUILDS in a mutation step, for plan_builds, which gets its output
# in plan_out.
# Globals:
#   plan_out (plan_builds', set)
# Arguments:
#   The image id, then each program and its source.
plan_step() {
  local image="$1"
  shift
  plan_out="$(instance::step mutation -- env VENV="${VENV}" sh -c \
    "${PLAN_BUILDS}" sh "${image}" "${MULL_CC}" "${MULL_CXX}" "$@")"
}

# Narrows the caller's programs and sources to the ones the check takes up:
# MUTATION_PROGRAMS names them when it is set and not empty (R8), otherwise the
# selector does. Fails when MUTATION_PROGRAMS names none of the listing's.
# Arguments:
#   The selector.
select_programs() {
  if [[ -z "${MUTATION_PROGRAMS:-}" ]]; then
    "$1"
    return
  fi
  limit_programs
  if ((${#programs[@]} == 0)); then
    echo "no C test program has a source to mutate"
    return 1
  fi
}

# Mutation-tests each C test program the selector takes up against its own
# source, one program at a time, each in a mutation step with the work volume's
# mutants/ folder emptied first (two-instances R27), and fails when any score is
# under MUTATION_MIN percent. The equivalent-mutant list is checked first, over
# every program, so a malformed line fails before any program is mutated. The
# programs' result lines are added to RESULTS in the programs' order, then the
# scope's lines and the counts. When the selector leaves no program, nothing is
# planned or mutated (R12).
# Arguments:
#   The selector.
mutate_c_programs() {
  local index listing program source programs=() sources=() kept status=0
  local scorer reused=0 built=0 unknowns=() image scope_lines=()
  local -A planned=()
  listing="$(test_program_listing)" || return 1
  while read -r program source; do
    [[ -n "${program}" && "${source}" != - ]] || continue
    programs+=("${program}")
    sources+=("${source}")
  done <<<"${listing}"
  if ((${#programs[@]} == 0)); then
    echo "no C test program has a source to mutate"
    return 1
  fi
  kept="$(read_only "${VENV}/python" \
    /os/scripts/on-audit/mutation/score-mull-report.py check-list "${EQUIVALENT_MUTANTS}" \
    "${sources[@]}")" || return 1
  select_programs "$1" || return 1
  if ((${#programs[@]} > 0)); then
    # The scorer's code, not its comments or docstrings, keys each pass
    # record (mutation-speed R2); the command reads no store, so a folder of
    # the step's own stands for one.
    # shellcheck disable=SC2016 # The step's shell expands these.
    scorer="$(read_only sh -c '"$1" -m tools.store --store "$(mktemp -d)" \
      python-key scripts/on-audit/mutation/score-mull-report.py' sh "${VENV}/python")" \
      || return 1
    image="$(instance::image_id)" || return 1
    plan_builds
  fi
  mutate_in_lanes "${scorer}" || status=1
  [[ -z "${kept}" ]] || printf '%s\n' "${kept}" >>"${RESULTS}"
  # Which programs were left out, and why every program wasn't (R6, R11).
  ((${#scope_lines[@]} == 0)) || printf '%s\n' "${scope_lines[@]}" >>"${RESULTS}"
  # How many programs were built, the others being reused builds
  # (mutation-build-reuse R13).
  printf 'built %d of %d programs, the rest unchanged since they were built\n' \
    "${built}" "${#programs[@]}" >>"${RESULTS}"
  # Which programs' inputs are unknown, and why (audit-unknown-inputs R1).
  ((${#unknowns[@]} == 0)) || printf '%s\n' "${unknowns[@]}" >>"${RESULTS}"
  printf 'inputs unknown for %d of %d programs\n' \
    "${#unknowns[@]}" "${#programs[@]}" >>"${RESULTS}"
  # How many programs were reused, so the audit's log shows it (R35).
  printf 'reused %d of %d programs, unchanged since they passed\n' \
    "${reused}" "${#programs[@]}" >>"${RESULTS}"
  return "${status}"
}

# Prints how many programs to mutate at once: MUTATION_LANES when it is set,
# otherwise two when the free memory holds two mutation steps, else one
# (mutation-speed R3).
mutation_lanes() {
  local lanes="${MUTATION_LANES:-}"
  if [[ -z "${lanes}" ]]; then
    lanes="$(read_only sh scripts/lib/jobs-by-memory.sh mutation)" || lanes=1
  fi
  ((lanes >= 1)) || lanes=1
  ((lanes <= 2)) || lanes=2
  printf '%s\n' "${lanes}"
}

# Mutation-tests the caller's programs in up to two lanes at once, each lane
# taking every other program in order, in a mutation step and work folder of
# its own (mutation-speed R3). Each program's result lines and counts go to
# files of their own, which are then added to RESULTS and to the caller's
# counts in the programs' order, so the results read as when one program
# runs at a time.
# Globals:
#   programs, sources (read); built, reused, unknowns, RESULTS (changed)
# Arguments:
#   The scorer's hash.
mutate_in_lanes() {
  local scorer="$1" lanes lane dir index status=0 pids=() pid
  lanes="$(mutation_lanes)"
  dir="$(mktemp -d "${CLEANUP_DIR}/lanes.XXXXXX")" || return 1
  for ((lane = 0; lane < lanes; lane++)); do
    mutate_lane "${lane}" "${lanes}" "${dir}" "${scorer}" &
    pids+=("$!")
  done
  # Other checkouts' gates take a turn between programs (heavy-turns R3).
  heavy_turn::between_lanes "${dir}" 'c mutation tests' "${pids[@]}"
  for pid in "${pids[@]}"; do
    wait "${pid}" || status=1
  done
  for index in "${!programs[@]}"; do
    [[ ! -e "${dir}/${index}.results" ]] || cat -- "${dir}/${index}.results" >>"${RESULTS}"
    [[ ! -e "${dir}/${index}.built" ]] || built=$((built + 1))
    [[ ! -e "${dir}/${index}.reused" ]] || reused=$((reused + 1))
    [[ ! -e "${dir}/${index}.unknown" ]] || unknowns+=("$(<"${dir}/${index}.unknown")")
    [[ ! -e "${dir}/${index}.failed" ]] || status=1
  done
  return "${status}"
}

# Mutates the programs of one lane, one after another: those whose index
# leaves the lane's number when divided by the number of lanes.
# Before each, it parks while the audit gives a heavy turn (heavy-turns R3).
# Arguments:
#   The lane (0 or 1), the number of lanes, the folder of the programs'
#   files and the scorer's hash.
mutate_lane() {
  local lane="$1" lanes="$2" dir="$3" scorer="$4" index
  for index in "${!programs[@]}"; do
    ((index % lanes == lane)) || continue
    heavy_turn::park "${dir}" "${lane}"
    step::timed "mutating ${programs[index]}" mutate_program \
      "${programs[index]}" "${sources[index]}" "${scorer}" "${dir}/${index}" \
      "${lane}" || : >"${dir}/${index}.failed"
  done
}

# Mutation-tests one C test program in a mutation step and scores it in a
# scorer step, writing its result lines to <stem>.results; a program
# unchanged since it passed keeps the result lines it had then, unscored, and
# leaves <stem>.reused; a program whose step built it, even when that
# failed, leaves <stem>.built; one whose inputs are unknown leaves its line
# in <stem>.unknown.
# Globals:
#   image and planned (read)
# Arguments:
#   The program, its source, the scorer's hash, the stem of its files'
#   names, and its lane (0 or 1), which names its step's kind and folder.
mutate_program() {
  local program="$1" source="$2" stem="$4" compiler="${MULL_CC}" out
  local kind=mutation mutants=mutants
  if [[ "$5" == 1 ]]; then
    kind=mutation-2
    mutants='mutants-2'
  fi
  [[ "${source}" != *.cc ]] || compiler="${MULL_CXX}"
  instance::empty "${mutants}" || return 1
  local step_status=0 reason=
  out="$(instance::step "${kind}" -- env VENV="${VENV}" sh -c \
    "${MULL_PROGRAM}" sh "${program}" "${source}" "${compiler}" \
    "${MULL_TIMEOUT_MS}" "${MUTATION_MIN}" "${EQUIVALENT_MUTANTS}" \
    "$3" "${image}" "${planned[${program}]:--}")" || step_status=$?
  # The step's first line says whether it built the program or reused a build,
  # and a failed build counts as built (mutation-build-reuse R13).
  [[ "${out%%$'\n'*}" != built ]] || : >"${stem}.built"
  if [[ "${out}" == *$'\n'* ]]; then
    out="${out#*$'\n'}"
  else
    out=
  fi
  # The reason is kept even when the step fails afterwards (R3).
  if [[ "${out}" == *$'\nunknown '* ]]; then
    reason="${out##*$'\n'unknown }"
    printf 'inputs unknown: %s: %s\n' "${program}" "${reason%%$'\n'*}" >"${stem}.unknown"
    out="${out%%$'\n'unknown *}"
  fi
  ((step_status == 0)) || return 1
  if [[ "${out}" == unchanged$'\n'* ]]; then
    # The same result lines as when it passed (R29).
    printf 'not mutating %s: unchanged since it passed\n' "${program}" >&2
    : >"${stem}.reused"
    printf '%s\n' "${out#unchanged$'\n'}" >"${stem}.results"
    return 0
  fi
  instance::step scorer -- env VENV="${VENV}" sh -c "${MULL_SCORE}" sh \
    "${program}" "${EQUIVALENT_MUTANTS}" "${MUTATION_MIN}" "${source}" \
    "${out#key }" >"${stem}.results"
}

# Succeeds when scripts/on-commit/gate.bash --all already passed on these files: the
# checkout is clean and either vibes' check-all says it passed this tree
# (VIBES_CHECK_ALL_PASSED is the tree of HEAD) or the store holds a full-run
# pass for it (gate-speed-3 R19). When the store can't be read, it fails, and
# the gate runs (R20).
already_passed() {
  local tree
  tree="$(full_run_pass::clean_tree)"
  [[ -n "${tree}" ]] || return 1
  [[ "${VIBES_CHECK_ALL_PASSED:-}" == "${tree}" ]] \
    || full_run_pass::found "${tree}"
}

# Runs the gate in full, unless check-all already passed it on these files,
# which saves running every check and test a second time. The gate's --all
# run gives waiting commit gates turns between its own checks (heavy-turns
# R6), as it is one check here of up to 49 minutes.
gate_step() {
  if already_passed; then
    printf '[%s] ok: gate (already passed on this tree)\n' "$(step::now)"
  else
    check 'gate' scripts/on-commit/gate.bash --all
  fi
}

# Keeps the folder, the last of the body's arguments, which start_priority::
# launch adds, in START_PRIORITY_DIR, not exported, for start_priority::run.
# The audit takes no other argument.
# Arguments:
#   The body's arguments, after its own word.
body_folder() {
  START_PRIORITY_DIR="${!#}"
}

# Runs the smoke test with its output kept in a file, prints it, and adds the
# run's time lines to the check's result lines (smoke-speed R14): each row's
# `  time` line, each boot's and the run's, and any near-limit line, in the
# order the script printed them.
# Globals:
#   CLEANUP_DIR, RESULTS
# Returns:
#   The script's status.
smoke_test() {
  local out="${CLEANUP_DIR}/smoke-test.out" status=0 key=''
  key="$(smoke_key)" || key=''
  if [[ -n "${key}" && -e "${SMOKE_PASSED}/${key}" ]]; then
    printf 'smoke test: passed before on the same disk, kernel, scripts and QEMU (key %s)\n' \
      "${key}" | tee -a -- "${RESULTS}"
    return 0
  fi
  at_start_priority scripts/on-audit/boot-smoke-test-qemu.sh >"${out}" || status=$?
  cat -- "${out}"
  grep -E '^(  time  |boot [a-z0-9]+: [0-9]+ s$|smoke test: )' "${out}" \
    >>"${RESULTS}" || true
  if ((status == 0)) && [[ -n "${key}" ]]; then
    mkdir -p -- "${SMOKE_PASSED}" && : >"${SMOKE_PASSED}/${key}" || true
  fi
  return "${status}"
}

# The audit's records of the smoke tests that passed, one empty file a key
# (smoke_key), in the repository's common folder, which its worktrees
# share. Set by audit_run.
SMOKE_PASSED=''

# Prints the key of the smoke test of this tree's build: the disk, kernel and
# initramfs it boots, by their bytes; the scripts, command line, references
# and tools it reads, by their committed blobs; and QEMU's version and UEFI
# firmware. The same key boots the same bytes the same way, so a key that
# passed passes: an audit after a change that left the disk as it was booted
# it again, 4 minutes (process audit, 2026-12-28). Fails, printing nothing,
# when a file can't be read or one the test reads has uncommitted changes.
smoke_key() {
  local -r read=(scripts/on-audit scripts/during-make scripts/lib config
    tests/smoke tools/imagecmp)
  local qemu disk blobs version firmware
  [[ -z "$(git status --porcelain -- "${read[@]}")" ]] || return 1
  qemu="$(brew --prefix qemu 2>/dev/null)" || return 1
  disk="$(openssl dgst -sha256 -r build/solibre.img build/bzImage \
    build/initramfs.cpio)" || return 1
  blobs="$(git ls-files -s -- "${read[@]}")" || return 1
  version="$("${qemu}/bin/qemu-system-x86_64" --version)" || return 1
  firmware="$(openssl dgst -sha256 -r "${qemu}/share/qemu/edk2-x86_64-code.fd")" \
    || return 1
  printf '%s\n' "${disk}" "${blobs}" "${version}" "${firmware}" \
    | openssl dgst -sha256 -r | cut -d ' ' -f 1
}

# The checks of the audit, in order. The image's build and smoke test come
# before the gate's run of every check: the handoff gate builds no image, and
# an audit's build failed 73 minutes in, at a link the 155-second build
# found, behind the gate's run (files-app, 2026-12-29). They need nothing
# the gate's run makes.
audit_checks() {
  check 'build' make build
  check 'no-change build' no_change_build
  check 'smoke test' smoke_test
  gate_step
  check 'udev imports' udev_imports
  check 'helper imports' helper_imports
  check 'c++ edges' cxx_edges
  check 'fuzz' fuzz
  check 'text area speed' text_area_speed
  check 'sheet speed' sheet_speed
  check 'slider speed' slider_speed
  check 'controls speed' controls_speed
  check 'image pieces speed' image_pieces_speed
  check 'disk manifest' disk_manifest
  check 'amd64 image' build_amd64_image
  check 'make targets' make_targets
  check 'secrets in history' dev gitleaks git --redact --no-banner .
  check 'udev tests as display' udev_tests_as_display
  check 'device folder tests' device_folder_tests
  check 'process helper tests' process_helper_tests
}

# What the audit and scripts/by-hand/run-mutation-tests.sh share, which the
# calling script's main runs. Without the body's word, the front: starts the
# calling script (`$0`) as the body at a niceness above this one, with the CPU
# weight of the audit's runs, and ends with its status (gate-speed-3 R21, R22).
# With it, the body:
# opens a run, runs the checks, prints the slowest steps and exits 1 when a
# check failed.
# Arguments:
#   The name of the function that runs the checks, then the script's arguments.
audit_run() {
  local checks="$1"
  shift
  if [[ "${1:-}" != --start-priority-body ]]; then
    start_priority::launch "${AUDIT_NICENESS}" -- env \
      SOLIBRE_RUN_WEIGHT="${AUDIT_CPU_WEIGHT}" "${BASH}" "${0}" \
      --start-priority-body "$@"
    return
  fi
  shift
  body_folder "$@"
  cd -- "$(git rev-parse --show-toplevel)"
  # Each check's seconds in the last run of these checks, in the repository's
  # common folder, as an audit's worktree goes when it ends.
  CHECK_SECONDS="$(git rev-parse --path-format=absolute --git-common-dir)"
  SMOKE_PASSED="${CHECK_SECONDS}/solibre-smoke-passed"
  CHECK_SECONDS+="/solibre-${checks}-seconds"
  rm -f -- "${CHECK_SECONDS}.new"
  # Before any step makes anything: the gate step may be skipped, and the
  # build and coverage steps read the same times.
  take_parent_times || echo 'could not take the parent checkout'"'"'s times' >&2
  start_run run --audit
  keep_audit_view_record || echo 'could not record the audit view'"'"'s tree' >&2
  "${checks}"
  keep_check_seconds
  step::print_slowest

  if ((${#failed[@]} > 0)); then
    printf 'Failed: %s\n' "${failed[*]}" >&2
    script_fail "${#failed[@]} checks failed: ${failed[*]}"
  fi
}

main() {
  audit_run audit_checks "$@"
}

# Not run when a test sources the audit to call its functions.
if [[ "${BASH_SOURCE[0]}" == "${0}" ]]; then
  # shellcheck source=scripts/lib/script-log.sh
  . "$(dirname -- "$0")/../lib/script-log.sh"
  script_log_start --top "$@"
  main "$@"
fi
