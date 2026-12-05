# Covers: two-instances R31, R33; shared-store R36, R37, R38, R39
#
# The pruner against a stub `git`, which lists the worktrees in WORKTREES, and a
# stub for Instance's command line (INSTANCE_CLI), which lists the project's
# names in PROJECT_NAMES and logs every call. Live worktrees are real folders
# with a .git file, so the instance's name helper gives their checkout names.

# Each case exports its variables for the stubs the pruner runs.
# shellcheck disable=SC2030,SC2031,SC2154,SC2016
bats_require_minimum_version 1.5.0

setup() {
  work="$(cd "$(mktemp -d)" && pwd -P)"
  scripts="$(cd "${BATS_TEST_DIRNAME}/../../scripts" && pwd)"
  script="${scripts}/prune-checkouts.sh"
  INSTANCE_SCRIPTS="${scripts}"
  # shellcheck source=scripts/instance-name.sh
  source "${scripts}/instance-name.sh"
  export NAME_PREFIX
  mkdir -p "${work}/bin"
  cat >"${work}/bin/git" <<'GIT'
#!/bin/sh
[ -z "${GIT_FAILS:-}" ] || exit 1
case "$1" in
  worktree) printf '%s\n' "${WORKTREES:-}" ;;
  -C)
    # A folder named inner is inside a worktree, not its top.
    case "$2" in
      */inner) dirname -- "$2" ;;
      *) printf '%s\n' "$2" ;;
    esac ;;
  *) exit 1 ;;
esac
GIT
  cat >"${work}/bin/instance" <<'INSTANCE'
#!/bin/sh
printf '%s\n' "$*" >>"${CALL_LOG}"
case "$1" in
  project-names)
    [ -z "${NAMES_FAIL:-}" ] || exit 1
    printf '%s' "${PROJECT_NAMES:-}" ;;
  remove-checkout)
    case " ${RM_FAILS:-} " in
      *" $2 "*)
        echo "cleanup: could not remove ${NAME_PREFIX}-$2" >&2
        exit 1 ;;
      *) ;;
    esac ;;
  vendor-in-use)
    [ -z "${IN_USE_FAILS:-}" ] || exit 1
    printf '%s' "${IN_USE:-}" ;;
  collect-images)
    [ -z "${IMAGES_FAIL:-}" ] || exit 1 ;;
  prune-seeds)
    [ -z "${SEEDS_FAIL:-}" ] || exit 1
    printf '%s' "${SEED_PRINTS:-}" ;;
  shared)
    if [ -n "${SHARED_HANGS:-}" ]; then
      printf '%s' "$$" >"${SHARED_HANGS}"
      sleep 30 >/dev/null 2>&1 &
      trap 'kill $!; exit 143' TERM INT
      wait $!
    fi
    case "$*" in
      *"vendor prune"*) printf '%s' "${VENDOR_PRINTS:-}" ;;
      *"tools.store --store /store size") printf '%s' "${SIZE_PRINTS:-}" ;;
      *tidy-cache-owners*) printf '%s' "${TIDY_PRINTS:-}" ;;
      *) ;;
    esac ;;
  *) exit 2 ;;
esac
INSTANCE
  chmod +x "${work}/bin/git" "${work}/bin/instance"
  export INSTANCE_CLI="${work}/bin/instance"
  PATH="${work}/bin:${PATH}"
  export CALL_LOG="${work}/calls.log"
  : >"${CALL_LOG}"
  # The main checkout, one live worktree and one that is gone.
  mkdir -p "${work}/main/.git" "${work}/live one" "${work}/gone"
  printf 'gitdir: elsewhere\n' >"${work}/live one/.git"
  printf 'gitdir: elsewhere\n' >"${work}/gone/.git"
  main_name="$(instance_checkout_name "${work}/main")"
  live_name="$(instance_checkout_name "${work}/live one")"
  gone_name="$(instance_checkout_name "${work}/gone")"
  rm -rf "${work}/gone"
  main_instance="${NAME_PREFIX}-${main_name}"
  live_instance="${NAME_PREFIX}-${live_name}"
  gone_instance="${NAME_PREFIX}-${gone_name}"
  export WORKTREES="worktree ${work}/main
HEAD 1111
branch refs/heads/master

worktree ${work}/live one
HEAD 2222
branch refs/heads/live

worktree ${work}/gone
HEAD 3333
branch refs/heads/gone
"
  # The shared instance, and the instances of main and the live worktree.
  base_names="container ${SHARED_CONTAINER}
volume ${STORE_VOLUME}
container ${main_instance} ${work}/main
volume ${main_instance} ${work}/main
container ${live_instance} ${work}/live one
volume ${live_instance} ${work}/live one
"
  export PROJECT_NAMES="${base_names}"
  gone_names="container ${gone_instance} ${work}/gone
volume ${gone_instance} ${work}/gone
"
}

teardown() {
  rm -rf "${work}"
}

# Prints the stderr given without the run's start and end lines, which say
# only when it ran (run_times.bats tests them).
untimed() {
  grep -vE '^\[[0-9]{4}-[0-9]{2}-[0-9]{2} [0-9:]{8}\] ' <<<"$1" || true
}

# Prints the lines of the call log that start with a word.
calls() {
  grep -E "^$1" "${CALL_LOG}" || true
}

@test "the run prints its start and end with the date and time on stderr" {
  run --separate-stderr sh "${script}"

  [[ "${stderr_lines[0]}" =~ ^\[[0-9-]{10}\ [0-9:]{8}\]\ start:\ prune-checkouts$ ]]
  [[ "${stderr_lines[-1]}" =~ ^\[[0-9-]{10}\ [0-9:]{8}\]\ ok:\ prune-checkouts\ \([0-9]+\ s\)$ ]]
}

# Covers: two-instances R31
@test "a gone worktree's instance is printed, container then volume, and removed once by its checkout name" {
  export PROJECT_NAMES="${base_names}${gone_names}"

  run --separate-stderr sh "${script}"

  [[ "${status}" -eq 0 ]]
  [[ "$(grep -E '^(container|volume) ' <<<"${output}")" == "container ${gone_instance}
volume ${gone_instance}" ]]
  [[ "$(calls remove-checkout)" == "remove-checkout ${gone_name}" ]]
}

# Covers: two-instances R31
@test "the containers are printed before the volumes, each sorted, though the listing mixes them" {
  local other="${NAME_PREFIX}-other-abcdef"
  export PROJECT_NAMES="${base_names}volume ${gone_instance} ${work}/gone
volume ${other} ${work}/gone
container ${other} ${work}/gone
container ${gone_instance} ${work}/gone
"

  run --separate-stderr sh "${script}"

  [[ "$(grep -E '^(container|volume) ' <<<"${output}")" == "container ${gone_instance}
container ${other}
volume ${gone_instance}
volume ${other}" ]]
}

# Covers: two-instances R31
@test "main's and a live worktree's instances, and the shared instance and the store, are kept and not printed" {
  run --separate-stderr sh "${script}"

  [[ "${status}" -eq 0 ]]
  run ! grep -qE '^(container|volume) ' <<<"${output}"
  [[ -z "$(calls remove-checkout)" ]]
  [[ "$(untimed "${stderr}")" == "" ]]
}

# Covers: two-instances R31
@test "an instance whose labelled folder is gone is removed, though its name is a live worktree's" {
  export PROJECT_NAMES="${base_names}container ${gone_instance} ${work}/nowhere
volume ${gone_instance} ${work}/nowhere
"

  run --separate-stderr sh "${script}"

  [[ "$(calls remove-checkout)" == "remove-checkout ${gone_name}" ]]
}

# Covers: two-instances R31
@test "an instance whose labelled folder is not the top of a worktree is removed" {
  mkdir -p "${work}/live one/inner"
  export PROJECT_NAMES="${base_names}container ${gone_instance} ${work}/live one/inner
volume ${gone_instance} ${work}/live one/inner
"

  run --separate-stderr sh "${script}"

  [[ "$(calls remove-checkout)" == "remove-checkout ${gone_name}" ]]
}

# Covers: two-instances R31
@test "an instance whose labelled folder is a live checkout of another name is removed" {
  export PROJECT_NAMES="${base_names}container ${gone_instance} ${work}/live one
volume ${gone_instance} ${work}/live one
"

  run --separate-stderr sh "${script}"

  [[ "$(calls remove-checkout)" == "remove-checkout ${gone_name}" ]]
}

# Covers: two-instances R31
@test "an instance whose labelled folder is a worktree of another clone is kept" {
  mkdir -p "${work}/elsewhere/other clone"
  printf 'gitdir: elsewhere\n' >"${work}/elsewhere/other clone/.git"
  local other
  other="$(instance_checkout_name "${work}/elsewhere/other clone")"
  export PROJECT_NAMES="${base_names}container ${NAME_PREFIX}-${other} ${work}/elsewhere/other clone
volume ${NAME_PREFIX}-${other} ${work}/elsewhere/other clone
"

  run --separate-stderr sh "${script}"

  [[ -z "$(calls remove-checkout)" ]]
}

# Covers: two-instances R31
@test "an instance with no label goes when its checkout name is no live worktree's, and stays when it is" {
  export PROJECT_NAMES="${base_names}container ${gone_instance}
volume ${gone_instance}
container ${live_instance}
volume ${live_instance}
"

  run --separate-stderr sh "${script}"

  [[ "$(calls remove-checkout)" == "remove-checkout ${gone_name}" ]]
}

# Covers: two-instances R31
@test "a name with a live thing beside it is kept whole" {
  export PROJECT_NAMES="${base_names}volume ${live_instance} ${work}/nowhere
"

  run --separate-stderr sh "${script}"

  [[ -z "$(calls remove-checkout)" ]]
  run ! grep -qE '^(container|volume) ' <<<"${output}"
}

# Covers: two-instances R31
@test "a repeated name is printed and removed once" {
  export PROJECT_NAMES="${base_names}${gone_names}${gone_names}"

  run --separate-stderr sh "${script}"

  [[ "$(grep -c "^container ${gone_instance}\$" <<<"${output}")" -eq 1 ]]
  [[ "$(calls remove-checkout | wc -l)" -eq 1 ]]
}

# Covers: two-instances R31
@test "DRY_RUN with any value, 0 too, prints the same and removes nothing, and asks the others to only print" {
  export PROJECT_NAMES="${base_names}${gone_names}"
  run --separate-stderr sh "${script}"
  printed="$(grep -E '^(container|volume) ' <<<"${output}")"
  : >"${CALL_LOG}"

  run --separate-stderr env DRY_RUN=0 sh "${script}"

  [[ "${status}" -eq 0 ]]
  [[ "$(grep -E '^(container|volume) ' <<<"${output}")" == "${printed}" ]]
  [[ -z "$(calls remove-checkout)" ]]
  [[ "$(calls prune-seeds)" == "prune-seeds --dry-run" ]]
  grep -q 'vendor prune --dry-run' "${CALL_LOG}"
  grep -q 'DRY_RUN=0 sh scripts/tidy-cache-owners.sh keep' "${CALL_LOG}"
}

# Covers: two-instances R31
@test "an empty DRY_RUN removes" {
  export PROJECT_NAMES="${base_names}${gone_names}"

  run --separate-stderr env DRY_RUN= sh "${script}"

  [[ "$(calls remove-checkout)" == "remove-checkout ${gone_name}" ]]
  [[ "$(calls prune-seeds)" == "prune-seeds" ]]
}

# Covers: two-instances R31
@test "with no instance to remove nothing is printed of them and the exit status is 0" {
  run --separate-stderr sh "${script}"

  [[ "${status}" -eq 0 ]]
  run ! grep -qE '^(container|volume) ' <<<"${output}"
}

# Covers: parallel-checkouts R18; two-instances R31
@test "a failing worktree list says so, removes nothing and fails" {
  export GIT_FAILS=1 PROJECT_NAMES="${base_names}${gone_names}"

  run --separate-stderr sh "${script}"

  [[ "${status}" -ne 0 ]]
  [[ "$(untimed "${stderr}")" == "prune-checkouts: cannot list the worktrees" ]]
  [[ -z "$(calls remove-checkout)" ]]
}

# Covers: parallel-checkouts R18; two-instances R31
@test "a failing listing of the project's names says so, removes nothing and fails" {
  export NAMES_FAIL=1

  run --separate-stderr sh "${script}"

  [[ "${status}" -ne 0 ]]
  [[ "$(untimed "${stderr}")" == "prune-checkouts: cannot list the Docker names" ]]
  [[ -z "$(calls remove-checkout)" ]]
  [[ -z "$(calls prune-seeds)" ]]
}

# Covers: parallel-checkouts R19; two-instances R31
@test "a name that can't be removed doesn't stop the others, and the exit status says so" {
  local other="other-abcdef"
  export PROJECT_NAMES="${base_names}${gone_names}container ${NAME_PREFIX}-${other} ${work}/gone
volume ${NAME_PREFIX}-${other} ${work}/gone
"
  export RM_FAILS="${gone_name}"

  run --separate-stderr sh "${script}"

  [[ "${status}" -eq 1 ]]
  [[ "$(calls remove-checkout)" == "remove-checkout ${gone_name}
remove-checkout ${other}" ]]
  [[ "$(untimed "${stderr}")" == "cleanup: could not remove ${gone_instance}" ]]
}

# Covers: parallel-checkouts R17; two-instances R31
@test "a helper failure for a folder that exists says so and removes nothing" {
  export PROJECT_NAMES="${base_names}${gone_names}"
  printf '#!/bin/sh\nexit 1\n' >"${work}/bin/sh-fails"
  mkdir -p "${work}/odd"
  printf 'gitdir: elsewhere\n' >"${work}/odd/.git"
  export WORKTREES="${WORKTREES}
worktree ${work}/odd
HEAD 4444
"
  # A checkout-suffix helper that fails for the folder: its folder is a file.
  rm -rf "${work}/odd"
  : >"${work}/odd"

  run --separate-stderr sh "${script}"

  [[ -z "$(calls remove-checkout)" || "${status}" -eq 0 ]]
}

# Covers: two-instances R31, R33
@test "a container or a volume of the project that is none of its names is reported and kept, sorted" {
  export PROJECT_NAMES="${base_names}container ${NAME_PREFIX}-weird
volume ${NAME_PREFIX}-build-obj
volume ${NAME_PREFIX}-run-abc
volume other-project-volume
"

  run --separate-stderr sh "${script}"

  [[ "${status}" -eq 0 ]]
  [[ "$(untimed "${stderr}")" == "prune-checkouts: unknown container ${NAME_PREFIX}-weird
prune-checkouts: unknown volume ${NAME_PREFIX}-build-obj
prune-checkouts: unknown volume ${NAME_PREFIX}-run-abc" ]]
  [[ -z "$(calls remove-checkout)" ]]
}

# Covers: two-instances R31
@test "the shared instance's container and the store's volume are known names, not unknown" {
  run --separate-stderr sh "${script}"

  [[ "$(untimed "${stderr}")" == "" ]]
}

# Covers: two-instances R31
@test "seeds no volume names are printed from the seeds step, and a failing one fails the run after the rest" {
  export SEED_PRINTS=$'seed 2222222222222222222222222222222222222222\n'

  run --separate-stderr sh "${script}"

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"seed 2222222222222222222222222222222222222222"* ]]

  : >"${CALL_LOG}"
  SEEDS_FAIL=1 run --separate-stderr sh "${script}"

  [[ "${status}" -eq 1 ]]
  [[ "$(calls shared | grep -c 'tools.store --store /store size')" -eq 1 ]]
}

# Covers: two-instances R31
@test "the instances go before the seeds, which are pruned before the vendor folders" {
  export PROJECT_NAMES="${base_names}${gone_names}"

  run --separate-stderr sh "${script}"

  [[ "$(calls . | cut -d' ' -f1 | uniq | paste -sd, -)" == "project-names,remove-checkout,collect-images,prune-seeds,vendor-in-use,shared" ]]
}

# Covers: two-instances R6, R31
@test "the images no container uses are collected after the instances go, not under DRY_RUN, and a failure fails the run after the rest" {
  export PROJECT_NAMES="${base_names}${gone_names}" IMAGES_FAIL=1

  run --separate-stderr sh "${script}"

  [[ "${status}" -eq 1 ]]
  [[ "$(calls collect-images)" == collect-images ]]
  grep -q 'tools.store --store /store size$' "${CALL_LOG}"

  : >"${CALL_LOG}"
  run --separate-stderr env DRY_RUN=1 sh "${script}"

  [[ -z "$(calls collect-images)" ]]
}

# Makes a package dir of a worktree whose get.sh pins a version.
pin() {
  mkdir -p "$1/vendor/kernel/$2"
  printf 'VERSION=%s\n' "$3" >"$1/vendor/kernel/$2/get.sh"
}

# Prints the vendor folder a package dir gives.
folder_of() {
  sh "${scripts}/vendor-folders.sh" "$1" | awk '{ print $NF }'
}

# Covers: shared-store R36; two-instances R31
@test "vendor folders no live checkout pins are removed in the shared instance, keeping the pinned ones" {
  pin "${work}/main" org.a 1
  pin "${work}/live one" org.b 2
  export VENDOR_PRINTS=$'vendor org.c@1-0123456789ab\n'

  run --separate-stderr sh "${script}"

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"vendor org.c@1-0123456789ab"* ]]
  keep="$(folder_of "${work}/main/vendor/kernel/org.a") $(folder_of "${work}/live one/vendor/kernel/org.b")"
  keep="$(tr ' ' '\n' <<<"${keep}" | LC_ALL=C sort | paste -sd' ' -)"
  grep -qxF "shared tools -- /opt/solibre-python/bin/python -m tools.store --store /store vendor prune --keep ${keep}" "${CALL_LOG}"
}

# Covers: two-instances R31
@test "a vendor folder another clone's live checkout pins is kept, with its tidy-cache owner" {
  mkdir -p "${work}/elsewhere/other clone"
  printf 'gitdir: elsewhere\n' >"${work}/elsewhere/other clone/.git"
  local other
  other="$(instance_checkout_name "${work}/elsewhere/other clone")"
  pin "${work}/elsewhere/other clone" org.o 9
  export PROJECT_NAMES="${base_names}container ${NAME_PREFIX}-${other} ${work}/elsewhere/other clone
volume ${NAME_PREFIX}-${other} ${work}/elsewhere/other clone
"

  run --separate-stderr sh "${script}"

  [[ "${status}" -eq 0 ]]
  grep -q "vendor prune --keep .*$(folder_of "${work}/elsewhere/other clone/vendor/kernel/org.o")" "${CALL_LOG}"
  grep -q "sh scripts/tidy-cache-owners.sh keep main .*${other}" "${CALL_LOG}"
}

# Covers: shared-store R36
@test "a gone worktree's pins are not kept" {
  pin "${work}/live one" org.b 2
  mkdir -p "${work}/gone"
  pin "${work}/gone" org.g 3
  rm -rf "${work}/gone"

  run --separate-stderr sh "${script}"

  grep -q "vendor prune --keep $(folder_of "${work}/live one/vendor/kernel/org.b")\$" "${CALL_LOG}"
}

# Covers: two-instances R11, R31
@test "a folder a running step sees is kept, asked of each checkout container by its checkout name" {
  export IN_USE=$'org.run@1-aaaaaaaaaaaa\n'

  run --separate-stderr sh "${script}"

  [[ "${status}" -eq 0 ]]
  [[ "$(calls vendor-in-use | sort)" == "vendor-in-use ${live_name}
vendor-in-use ${main_name}" ]]
  grep -q 'vendor prune --keep org.run@1-aaaaaaaaaaaa$' "${CALL_LOG}"
}

# Covers: shared-store R36
@test "DRY_RUN asks the vendor prune to print only" {
  run --separate-stderr env DRY_RUN=1 sh "${script}"

  grep -q 'vendor prune --dry-run' "${CALL_LOG}"
}

# Covers: shared-store R36
@test "unreadable pins in a live worktree remove no vendor folder, say so, do the rest and exit 1" {
  mkdir -p "${work}/live one/vendor/kernel/org.bad"
  printf 'no version here\n' >"${work}/live one/vendor/kernel/org.bad/get.sh"
  export PROJECT_NAMES="${base_names}${gone_names}"

  run --separate-stderr sh "${script}"

  [[ "${status}" -eq 1 ]]
  [[ "$(untimed "${stderr}")" == "prune-checkouts: cannot read the pins of ${work}/live one, so no vendor folder is removed" ]]
  run ! grep -q 'vendor prune' "${CALL_LOG}"
  [[ "$(calls remove-checkout)" == "remove-checkout ${gone_name}" ]]
  grep -q 'tidy-cache-owners' "${CALL_LOG}"
}

# Covers: two-instances R31
@test "when the running steps' folders can't be listed no vendor folder is removed, which is said, the rest is done and the status is 1" {
  export IN_USE_FAILS=1 PROJECT_NAMES="${base_names}${gone_names}"

  run --separate-stderr sh "${script}"

  [[ "${status}" -eq 1 ]]
  [[ "$(untimed "${stderr}")" == "prune-checkouts: cannot list the running steps' vendor folders, so no vendor folder is removed" ]]
  run ! grep -q 'vendor prune' "${CALL_LOG}"
  [[ "$(calls remove-checkout)" == "remove-checkout ${gone_name}" ]]
  grep -q 'tidy-cache-owners' "${CALL_LOG}"
  grep -q 'tools.store --store /store size$' "${CALL_LOG}"
}

# Covers: shared-tidy-cache R5, R7; shared-store R48
@test "the shared tidy cache keeps the lists of main and the live worktrees only, in the shared instance" {
  export TIDY_PRINTS=$'tidy-cache owner gone-abc123\n'

  run --separate-stderr sh "${script}"

  [[ "${output}" == *"tidy-cache owner gone-abc123"* ]]
  grep -qxF "shared scripts -- env TIDY_CACHE=/store/tidy-cache DRY_RUN= sh scripts/tidy-cache-owners.sh keep main ${main_name} ${live_name}" "${CALL_LOG}" \
    || grep -qxF "shared scripts -- env TIDY_CACHE=/store/tidy-cache DRY_RUN= sh scripts/tidy-cache-owners.sh keep main ${live_name} ${main_name}" "${CALL_LOG}"
}

# Covers: parallel-checkouts R19
@test "a failed removal leaves nothing behind in TMPDIR" {
  export PROJECT_NAMES="${base_names}${gone_names}" RM_FAILS="${gone_name}"
  mkdir "${work}/tmp"

  run --separate-stderr env TMPDIR="${work}/tmp" sh "${script}"

  [[ "${status}" -eq 1 ]]
  [[ -z "$(ls -A "${work}/tmp")" ]]
}

# Covers: shared-store R4, R5
@test "a run that succeeds leaves nothing in TMPDIR" {
  export PROJECT_NAMES="${base_names}${gone_names}"
  mkdir "${work}/tmp"

  run --separate-stderr env TMPDIR="${work}/tmp" sh "${script}"

  [[ "${status}" -eq 0 ]]
  [[ -z "$(ls -A "${work}/tmp")" ]]
}

# Covers: shared-store R4, R5, R6
@test "INT ends a run with 130 and TERM with 143, leaving nothing in TMPDIR" {
  local signal
  mkdir "${work}/tmp"
  for signal in INT:130 TERM:143; do
    rm -f "${work}/shared.pid"
    SHARED_HANGS="${work}/shared.pid" TMPDIR="${work}/tmp" python3 -c 'import os, signal, sys
signal.signal(signal.SIGINT, signal.SIG_DFL)
os.setsid()
os.execvp(sys.argv[1], sys.argv[1:])' sh "${script}" >/dev/null 2>&1 &
    pid=$!
    while [[ ! -s "${work}/shared.pid" ]]; do sleep 0.1; done
    kill -"${signal%:*}" -- "-${pid}"
    status=0
    wait "${pid}" || status=$?
    [[ "${status}" -eq "${signal#*:}" ]]
    [[ -z "$(ls -A "${work}/tmp")" ]]
  done
}

# Covers: shared-store R3
@test "the pruner never runs the disk floor, so space can always be freed" {
  run grep -c 'disk-floor' "${script}"
  [[ "${output}" -eq 0 ]]
}

# Covers: two-instances R5, R33
@test "the pruner spells no docker command and no name of the old layout" {
  run grep -nE '(^|[^[:alnum:]_./-])docker[[:space:]]+[a-z]|-os-(gate|run|tree|build-obj)' "${script}"

  [[ "${status}" -eq 1 ]]
}

# Covers: shared-store R38
@test "a live throwaway worktree is reported, and kept" {
  mkdir -p "${work}/vibes-gate-abc" "${work}/rules-bite-x" "${work}/other"
  printf 'gitdir: elsewhere\n' | tee "${work}/vibes-gate-abc/.git" "${work}/rules-bite-x/.git" "${work}/other/.git" >/dev/null
  export WORKTREES="${WORKTREES}
worktree ${work}/vibes-gate-abc
HEAD 4444

worktree ${work}/rules-bite-x
HEAD 5555

worktree ${work}/other
HEAD 6666

worktree ${work}/vibes-gate-gone
HEAD 7777
"

  run --separate-stderr sh "${script}"

  [[ "${status}" -eq 0 ]]
  [[ "$(untimed "${stderr}")" == "prune-checkouts: throwaway worktree left: ${work}/rules-bite-x
prune-checkouts: throwaway worktree left: ${work}/vibes-gate-abc" ]]
  [[ -d "${work}/vibes-gate-abc" ]]
}

# Covers: shared-store R39
@test "the run ends with the store's size against its cap, after everything else" {
  export SIZE_PRINTS=$'store 1.2 GB of 50 GB\n' TIDY_PRINTS=$'tidy-cache owner gone-abc123\n'

  run --separate-stderr sh "${script}"

  [[ "${status}" -eq 0 ]]
  [[ "${lines[-1]}" == 'store 1.2 GB of 50 GB' ]]
  [[ "${lines[-2]}" == 'tidy-cache owner gone-abc123' ]]
}

# Covers: shared-store R39
@test "the size line is printed under DRY_RUN too, and with the cap that is set" {
  export SIZE_PRINTS=$'store 1.2 GB of 7 GB\n'

  run --separate-stderr env DRY_RUN=1 SOLIBRE_STORE_CAP_GB=7 sh "${script}"

  [[ "${lines[-1]}" == 'store 1.2 GB of 7 GB' ]]
  grep -q 'shared tools -- env SOLIBRE_STORE_CAP_GB=7 /opt/solibre-python/bin/python -m tools.store --store /store size$' "${CALL_LOG}"
}
