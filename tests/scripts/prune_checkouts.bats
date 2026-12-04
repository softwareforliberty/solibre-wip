# Covers: parallel-checkouts R17, R18, R19; gate-speed R8
#
# The pruner against a stub `git`, which lists the worktrees in WORKTREES, and
# a stub `docker`, which lists the names in CONTAINERS, VOLUMES and IMAGES and
# logs every other call. Live worktrees are real folders with a .git file, so the helper
# gives their suffixes.

# Each case exports its variables for the stubs the pruner runs.
# shellcheck disable=SC2030,SC2031
bats_require_minimum_version 1.5.0

setup() {
  work="$(mktemp -d)"
  script="${BATS_TEST_DIRNAME}/../../scripts/prune-checkouts.sh"
  helper="${BATS_TEST_DIRNAME}/../../scripts/checkout-suffix.sh"
  mkdir -p "${work}/bin"
  cat >"${work}/bin/git" <<'GIT'
#!/bin/sh
[ -z "${GIT_FAILS:-}" ] || exit 1
printf '%s\n' "${WORKTREES:-}"
GIT
  cat >"${work}/bin/docker" <<'DOCKER'
#!/bin/sh
case "$1 $2" in
  "container ls")
    [ -z "${CONTAINER_LS_FAILS:-}" ] || exit 1
    printf '%s\n' "${CONTAINERS:-}" ;;
  "volume ls")
    [ -z "${VOLUME_LS_FAILS:-}" ] || exit 1
    printf '%s\n' "${VOLUMES:-}" ;;
  "image ls")
    [ -z "${IMAGE_LS_FAILS:-}" ] || exit 1
    printf '%s\n' "${IMAGES:-}" ;;
  "container inspect")
    # The folders running containers mount, one a line.
    printf '%s\n' "${MOUNTED:-}" ;;
  "run --rm")
    printf '%s\n' "$*" >>"${DOCKER_LOG}"
    if [ -n "${RUN_HANGS:-}" ]; then
      printf '%s' "$$" >"${RUN_HANGS}"
      sleep 30 >/dev/null 2>&1 &
      trap 'kill $!; exit 143' TERM INT
      wait $!
    fi
    case "$*" in
      *"store --store /store size") printf '%s' "${SIZE_PRINTS:-}" ;;
      *"store --store /store vendor prune"*) printf '%s' "${VENDOR_PRINTS:-}" ;;
      *) printf '%s' "${RUN_PRINTS:-}" ;;
    esac ;;
  *)
    printf '%s\n' "$*" >>"${DOCKER_LOG}"
    for name; do :; done
    case " ${RM_FAILS:-} " in
      *" ${name} "*) echo "docker: cannot remove ${name}" >&2; exit 1 ;;
    esac
    # Docker prints the name it removed.
    printf '%s\n' "${name}" ;;
esac
DOCKER
  # The image builder, which names this checkout's image (NO_IMAGE: it can't).
  cat >"${work}/bin/image-builder" <<'BUILDER'
#!/bin/sh
[ -z "${NO_IMAGE:-}" ] || exit 1
printf 'the-store-image\n'
BUILDER
  chmod +x "${work}/bin/git" "${work}/bin/docker" "${work}/bin/image-builder"
  export IMAGE_BUILDER="${work}/bin/image-builder"
  PATH="${work}/bin:${PATH}"
  export DOCKER_LOG="${work}/docker.log"
  : >"${DOCKER_LOG}"
  # The main checkout, one live worktree and one that is gone.
  mkdir -p "${work}/main/.git" "${work}/live one" "${work}/gone"
  printf 'gitdir: elsewhere\n' >"${work}/live one/.git"
  printf 'gitdir: elsewhere\n' >"${work}/gone/.git"
  live="$("${TEST_SHELL:-sh}" "${helper}" "${work}/live one")"
  gone="$("${TEST_SHELL:-sh}" "${helper}" "${work}/gone")"
  rm -rf "${work}/gone"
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
}

teardown() {
  rm -rf "${work}"
}

# Prints the stderr given without the run's start and end lines, which say
# only when it ran (run_times.bats tests them).
untimed() {
  grep -vE '^\[[0-9]{4}-[0-9]{2}-[0-9]{2} [0-9:]{8}\] ' <<<"$1" || true
}

@test "the run prints its start and end with the date and time on stderr" {
  export VOLUMES="" IMAGES=""

  run --separate-stderr "${TEST_SHELL:-sh}" "${script}"

  [[ "${stderr_lines[0]}" =~ ^\[[0-9-]{10}\ [0-9:]{8}\]\ start:\ prune-checkouts$ ]]
  [[ "${stderr_lines[-1]}" =~ ^\[[0-9-]{10}\ [0-9:]{8}\]\ ok:\ prune-checkouts\ \([0-9]+\ s\)$ ]]
}

# Covers: parallel-checkouts R17
@test "a gone worktree's volume and image are printed and removed, volumes first, each sorted" {
  export VOLUMES="myfoss-os-vendor-b${gone}
myfoss-os-build-obj${gone}
myfoss-os-build-obj${live}
myfoss-os-build-obj"
  export IMAGES="myfoss-os-dev${gone}
myfoss-os-dev-amd64${gone}
myfoss-os-dev${live}
myfoss-os-dev"

  run --separate-stderr "${TEST_SHELL:-sh}" "${script}"

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "volume myfoss-os-build-obj${gone}
volume myfoss-os-vendor-b${gone}
image myfoss-os-dev-amd64${gone}
image myfoss-os-dev${gone}" ]]
  [[ "$(<"${DOCKER_LOG}")" == "volume rm myfoss-os-build-obj${gone}
volume rm myfoss-os-vendor-b${gone}
image rm myfoss-os-dev-amd64${gone}
image rm myfoss-os-dev${gone}" ]]
}

# Covers: gate-speed R8
@test "a gone worktree's gate container is removed, by force and before its image" {
  export CONTAINERS="myfoss-os-gate${gone}
myfoss-os-gate${live}
myfoss-os-gate
unrelated"
  export IMAGES="myfoss-os-dev${gone}"

  run --separate-stderr "${TEST_SHELL:-sh}" "${script}"

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "container myfoss-os-gate${gone}
image myfoss-os-dev${gone}" ]]
  [[ "$(<"${DOCKER_LOG}")" == "container rm --force myfoss-os-gate${gone}
image rm myfoss-os-dev${gone}" ]]
}

# Covers: gate-speed R8
@test "a failing container list says so, removes nothing and fails" {
  export CONTAINER_LS_FAILS=1 VOLUMES="myfoss-os-build-obj${gone}" IMAGES=""

  run --separate-stderr "${TEST_SHELL:-sh}" "${script}"

  [[ "${status}" -ne 0 ]]
  # The cleanup's own list of containers fails too, and says so (R6).
  [[ "$(untimed "${stderr}")" == "prune-checkouts: cannot list the Docker names
cleanup: could not remove the containers of p"* ]]
  [[ ! -s "${DOCKER_LOG}" ]]
}

# Covers: parallel-checkouts R17
@test "a live worktree's names and the main names are kept" {
  export VOLUMES="myfoss-os-build-obj${live}
myfoss-os-vendor-fonts-me.rsms.inter${live}
myfoss-os-build-obj
myfoss-os-vendor-fonts-me.rsms.inter
unrelated-volume
unrelated-volume-0a1b2c"
  export IMAGES="myfoss-os-dev${live}
myfoss-os-dev
myfoss-os-dev-amd64
<none>
ubuntu"

  run --separate-stderr "${TEST_SHELL:-sh}" "${script}"

  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
  [[ ! -s "${DOCKER_LOG}" ]]
}

# Covers: parallel-checkouts R17
@test "a name that isn't suffixed is never removed, whatever its end" {
  export VOLUMES="myfoss-os-build-obj-0a1b2cd
myfoss-os-vendor-x-0A1B2C
myfoss-os-vendor-x-0a1b2g
myfoss-os-0a1b2c
other-0a1b2c"
  export IMAGES=""

  run --separate-stderr "${TEST_SHELL:-sh}" "${script}"

  [[ -z "${output}" ]]
  [[ ! -s "${DOCKER_LOG}" ]]
}

# Covers: parallel-checkouts R17
@test "a repeated name is printed and removed once" {
  export VOLUMES="myfoss-os-build-obj${gone}
myfoss-os-build-obj${gone}"
  export IMAGES=""

  run --separate-stderr "${TEST_SHELL:-sh}" "${script}"

  [[ "${output}" == "volume myfoss-os-build-obj${gone}" ]]
  [[ "$(wc -l <"${DOCKER_LOG}")" -eq 1 ]]
}

# Covers: parallel-checkouts R17
@test "DRY_RUN with any value, 0 too, prints the same and removes nothing" {
  export VOLUMES="myfoss-os-build-obj${gone}"
  export IMAGES="myfoss-os-dev${gone}"

  run --separate-stderr env DRY_RUN=1 "${TEST_SHELL:-sh}" "${script}"
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "volume myfoss-os-build-obj${gone}
image myfoss-os-dev${gone}" ]]
  [[ ! -s "${DOCKER_LOG}" ]]

  run --separate-stderr env DRY_RUN=0 "${TEST_SHELL:-sh}" "${script}"
  [[ "${output}" == "volume myfoss-os-build-obj${gone}
image myfoss-os-dev${gone}" ]]
  [[ ! -s "${DOCKER_LOG}" ]]
}

# Covers: parallel-checkouts R17
@test "an empty DRY_RUN removes" {
  export VOLUMES="myfoss-os-build-obj${gone}"
  export IMAGES=""

  run --separate-stderr env DRY_RUN= "${TEST_SHELL:-sh}" "${script}"

  [[ "$(<"${DOCKER_LOG}")" == "volume rm myfoss-os-build-obj${gone}" ]]
}

# Covers: parallel-checkouts R17
@test "with no orphans nothing is printed and the exit status is 0" {
  export VOLUMES="myfoss-os-build-obj"
  export IMAGES="myfoss-os-dev"

  run --separate-stderr "${TEST_SHELL:-sh}" "${script}"

  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" && -z "$(untimed "${stderr}")" ]]
}

# Covers: parallel-checkouts R17
@test "no names at all is no orphans" {
  export VOLUMES="" IMAGES=""

  run --separate-stderr "${TEST_SHELL:-sh}" "${script}"

  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
}

# Covers: parallel-checkouts R18
@test "a failing worktree list says so, removes nothing and fails" {
  export GIT_FAILS=1 VOLUMES="myfoss-os-build-obj${gone}" IMAGES=""

  run --separate-stderr "${TEST_SHELL:-sh}" "${script}"

  [[ "${status}" -ne 0 ]]
  [[ -z "${output}" ]]
  [[ "$(untimed "${stderr}")" == "prune-checkouts: cannot list the worktrees" ]]
  [[ ! -s "${DOCKER_LOG}" ]]
}

# Covers: parallel-checkouts R18
@test "a failing volume list says so, removes nothing and fails" {
  export VOLUME_LS_FAILS=1 IMAGES="myfoss-os-dev${gone}"

  run --separate-stderr "${TEST_SHELL:-sh}" "${script}"

  [[ "${status}" -ne 0 ]]
  [[ -z "${output}" ]]
  [[ "$(untimed "${stderr}")" == "prune-checkouts: cannot list the Docker names" ]]
  [[ ! -s "${DOCKER_LOG}" ]]
}

# Covers: parallel-checkouts R18
@test "a failing image list says so, removes nothing and fails, though the volumes listed" {
  export IMAGE_LS_FAILS=1 VOLUMES="myfoss-os-build-obj${gone}"

  run --separate-stderr "${TEST_SHELL:-sh}" "${script}"

  [[ "${status}" -ne 0 ]]
  [[ -z "${output}" ]]
  [[ "$(untimed "${stderr}")" == "prune-checkouts: cannot list the Docker names" ]]
  [[ ! -s "${DOCKER_LOG}" ]]
}

# Covers: parallel-checkouts R19
@test "a name that can't be removed doesn't stop the others, and the exit status says so" {
  export VOLUMES="myfoss-os-build-obj${gone}
myfoss-os-vendor-b${gone}"
  export IMAGES="myfoss-os-dev${gone}"
  export RM_FAILS="myfoss-os-build-obj${gone}"

  run --separate-stderr "${TEST_SHELL:-sh}" "${script}"

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == "volume myfoss-os-build-obj${gone}
volume myfoss-os-vendor-b${gone}
image myfoss-os-dev${gone}" ]]
  [[ "$(<"${DOCKER_LOG}")" == "volume rm myfoss-os-build-obj${gone}
volume rm myfoss-os-vendor-b${gone}
image rm myfoss-os-dev${gone}" ]]
  [[ "$(untimed "${stderr}")" == *"cannot remove myfoss-os-build-obj${gone}"* ]]
}

# Covers: parallel-checkouts R17
@test "an exported CDPATH doesn't make a live worktree's names orphans" {
  export VOLUMES="myfoss-os-build-obj${live}
myfoss-os-build-obj${gone}"
  export IMAGES=""
  repo="${BATS_TEST_DIRNAME}/../.."

  cd "${repo}" || return
  run --separate-stderr env CDPATH=".:${repo}" "${TEST_SHELL:-sh}" scripts/prune-checkouts.sh

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "volume myfoss-os-build-obj${gone}" ]]
}

# Covers: parallel-checkouts R17, R18
@test "a helper failure for a folder that exists says so and removes nothing" {
  mkdir -p "${work}/copy/scripts"
  cp "${script}" "${script%/*}/run-times.sh" "${script%/*}/cleanup.sh" \
    "${work}/copy/scripts/"
  printf '#!/bin/sh\nexit 1\n' >"${work}/copy/scripts/checkout-suffix.sh"
  export VOLUMES="myfoss-os-build-obj${live}
myfoss-os-build-obj${gone}" IMAGES=""

  run --separate-stderr "${TEST_SHELL:-sh}" "${work}/copy/scripts/prune-checkouts.sh"

  [[ "${status}" -ne 0 ]]
  [[ -z "${output}" ]]
  [[ "$(untimed "${stderr}")" == *"prune-checkouts: cannot list the worktrees" ]]
  [[ ! -s "${DOCKER_LOG}" ]]
}

@test "a volume none of Interfaces' names matches is reported and kept" {
  export VOLUMES="myfoss-os-vendor-vendor-kernel-org.kernel.linux
myfoss-os-obj${live}
myfoss-os-vendor-kernel-org.kernel.linux
myfoss-os-vendor-kernel-org.kernel.linux${live}
myfoss-os-build-obj${live}
myfoss-os-build-obj
myfoss-os-ccache
other-volume" IMAGES=""

  run --separate-stderr "${TEST_SHELL:-sh}" "${script}"

  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
  [[ "$(untimed "${stderr}")" == "prune-checkouts: unknown volume myfoss-os-ccache
prune-checkouts: unknown volume myfoss-os-obj${live}
prune-checkouts: unknown volume myfoss-os-vendor-kernel-org.kernel.linux
prune-checkouts: unknown volume myfoss-os-vendor-kernel-org.kernel.linux${live}
prune-checkouts: unknown volume myfoss-os-vendor-vendor-kernel-org.kernel.linux" ]]
  [[ ! -s "${DOCKER_LOG}" ]]
}

# Covers: shared-tidy-cache R5, R7; shared-store R48
@test "the store's tidy-cache keeps the lists of main and the live worktrees only, after a container that makes the store's folders" {
  local own image
  own="$("${TEST_SHELL:-sh}" "${helper}" "${script%/*}/..")"
  image=the-store-image
  export VOLUMES="myfoss-os-store" IMAGES="${image}"
  export RUN_PRINTS=$'tidy-cache owner gone-abc123\n'

  run --separate-stderr "${TEST_SHELL:-sh}" "${script}"

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == 'tidy-cache owner gone-abc123' ]]
  [[ -z "$(untimed "${stderr}")" ]]
  mapfile -t runs < <(grep '^run ' "${DOCKER_LOG}")
  [[ "${#runs[@]}" -eq 3 ]]
  [[ "${runs[0]}" == "run --rm --network none --name myfoss-os-prune-checkouts-p"*"${own} -v myfoss-os-store:/store -v "*":/os:ro -w /os ${image} /opt/solibre-python/bin/python -m tools.store --store /store vendor prune"* ]]
  [[ "${runs[1]}" == "run --rm --network none --name myfoss-os-prune-checkouts-p"*"${own} --mount type=volume,src=myfoss-os-store,dst=/tidy-cache,volume-subpath=tidy-cache -v "*":/os:ro -w /os ${image} env DRY_RUN= sh scripts/tidy-cache-owners.sh keep main ${live#-}" ]]
}

# Covers: shared-tidy-cache R5; shared-store R48
@test "a dry run asks the store's tidy-cache only to print" {
  local own
  own="$("${TEST_SHELL:-sh}" "${helper}" "${script%/*}/..")"
  export VOLUMES="myfoss-os-store" IMAGES="myfoss-os-dev${own}"

  run --separate-stderr env DRY_RUN=1 "${TEST_SHELL:-sh}" "${script}"

  grep -q ' env DRY_RUN=1 sh scripts/tidy-cache-owners.sh keep ' "${DOCKER_LOG}"
}

# Covers: shared-tidy-cache R5; shared-store R48
@test "without this checkout's image the store's tidy-cache is left, and that's said" {
  export VOLUMES="myfoss-os-store" IMAGES="" NO_IMAGE=1

  run --separate-stderr "${TEST_SHELL:-sh}" "${script}"

  [[ "${status}" -eq 0 ]]
  [[ "$(untimed "${stderr}")" == "prune-checkouts: no image of this checkout, so no vendor folder is removed"$'\n'"prune-checkouts: no image of this checkout, so the shared clang-tidy cache is left as it is" ]]
  [[ ! -s "${DOCKER_LOG}" ]]
}

# Covers: shared-store R48
@test "with no store volume the tidy step is skipped, and nothing is said about it" {
  local own
  own="$("${TEST_SHELL:-sh}" "${helper}" "${script%/*}/..")"
  export VOLUMES="myfoss-os-build-obj${live}" IMAGES="myfoss-os-dev${own}"

  run --separate-stderr "${TEST_SHELL:-sh}" "${script}"

  [[ "${status}" -eq 0 ]]
  [[ "$(untimed "${stderr}")" != *tidy* ]]
  [[ "${output}" != *tidy* ]]
  [[ "$(grep -c '^run ' "${DOCKER_LOG}")" -eq 0 ]]
}

# Covers: shared-tidy-cache R7; shared-store R37, R48
@test "the old tidy cache volume is a name of the base's layout: reported as unknown, kept, and never mounted" {
  local own
  own="$("${TEST_SHELL:-sh}" "${helper}" "${script%/*}/..")"
  export VOLUMES="myfoss-os-tidy-cache" IMAGES="myfoss-os-dev${own}"

  run --separate-stderr "${TEST_SHELL:-sh}" "${script}"

  [[ "${status}" -eq 0 ]]
  [[ "$(untimed "${stderr}")" == *"prune-checkouts: unknown volume myfoss-os-tidy-cache"* ]]
  [[ "$(grep -c '^run ' "${DOCKER_LOG}")" -eq 0 ]]
  run ! grep -q 'volume rm' "${DOCKER_LOG}"
}

# Covers: parallel-checkouts R19
@test "a failed removal leaves nothing behind in TMPDIR" {
  export VOLUMES="myfoss-os-build-obj${gone}" IMAGES="" RM_FAILS="myfoss-os-build-obj${gone}"
  mkdir "${work}/tmp"

  run --separate-stderr env TMPDIR="${work}/tmp" "${TEST_SHELL:-sh}" "${script}"

  [[ "${status}" -eq 1 ]]
  [[ -z "$(ls -A "${work}/tmp")" ]]
}

# Covers: shared-store R4, R5
@test "a run that succeeds leaves nothing in TMPDIR" {
  export VOLUMES="myfoss-os-build-obj${gone}" IMAGES=""
  mkdir "${work}/tmp"

  run --separate-stderr env TMPDIR="${work}/tmp" "${TEST_SHELL:-sh}" "${script}"

  [[ "${status}" -eq 0 ]]
  [[ -z "$(ls -A "${work}/tmp")" ]]
}

# Covers: shared-store R4, R5, R6
@test "INT ends a run with 130 and TERM with 143, leaving nothing in TMPDIR" {
  local own signal
  own="$("${TEST_SHELL:-sh}" "${helper}" "${script%/*}/..")"
  export VOLUMES="myfoss-os-store" IMAGES="myfoss-os-dev${own}"
  mkdir "${work}/tmp"
  for signal in INT:130 TERM:143; do
    rm -f "${work}/docker.pid"
    RUN_HANGS="${work}/docker.pid" TMPDIR="${work}/tmp" python3 -c 'import os, signal, sys
signal.signal(signal.SIGINT, signal.SIG_DFL)
os.setsid()
os.execvp(sys.argv[1], sys.argv[1:])' "${TEST_SHELL:-sh}" "${script}" >/dev/null 2>&1 &
    pid=$!
    while [[ ! -s "${work}/docker.pid" ]]; do sleep 0.1; done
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

# Makes a package dir of a worktree whose get.sh pins a version.
pin() {
  mkdir -p "$1/vendor/kernel/$2"
  printf 'VERSION=%s\n' "$3" >"$1/vendor/kernel/$2/get.sh"
}

# Prints the vendor folder a package dir gives.
folder_of() {
  "${TEST_SHELL:-sh}" "${helper%/*}/vendor-folders.sh" "$1" | awk '{ print $NF }'
}

# Sets own and image to this checkout's suffix and image, and the store and
# the image to exist.
with_store() {
  own="$("${TEST_SHELL:-sh}" "${helper}" "${script%/*}/..")"
  image=the-store-image
  export VOLUMES="${VOLUMES:-myfoss-os-store}" IMAGES="${image}"
}

# Covers: shared-store R36
@test "vendor folders no live checkout pins are removed by one container that mounts the store whole" {
  local own image kept_main kept_live vendor
  with_store
  pin "${work}/main" org.a 1
  pin "${work}/live one" org.b 2
  kept_main="$(folder_of "${work}/main/vendor/kernel/org.a")"
  kept_live="$(folder_of "${work}/live one/vendor/kernel/org.b")"
  export VENDOR_PRINTS=$'vendor org.old@1-0123456789ab\n'

  run --separate-stderr "${TEST_SHELL:-sh}" "${script}"

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *'vendor org.old@1-0123456789ab'* ]]
  vendor="$(grep '^run .*vendor prune' "${DOCKER_LOG}")"
  [[ "${vendor}" == *" -v myfoss-os-store:/store "* ]]
  [[ "${vendor}" == *"-w /os ${image} /opt/solibre-python/bin/python -m tools.store --store /store vendor prune --keep "* ]]
  [[ "${vendor}" != *--dry-run* ]]
  [[ " ${vendor} " == *" ${kept_main} "* ]]
  [[ " ${vendor} " == *" ${kept_live} "* ]]
  [[ " ${vendor} " != *" org.old@1-0123456789ab "* ]]
}

# Covers: shared-store R36
@test "a gone worktree's pins are not kept" {
  local own image gone_folder vendor
  with_store
  pin "${work}/main" org.a 1
  mkdir -p "${work}/gone"
  pin "${work}/gone" org.z 9
  gone_folder="$(folder_of "${work}/gone/vendor/kernel/org.z")"
  rm -rf "${work}/gone"

  run --separate-stderr "${TEST_SHELL:-sh}" "${script}"

  vendor="$(grep '^run .*vendor prune' "${DOCKER_LOG}")"
  [[ " ${vendor} " != *" ${gone_folder} "* ]]
}

# Covers: shared-store R36
@test "a folder a running container mounts is kept" {
  local own image vendor
  with_store
  pin "${work}/main" org.a 1
  export CONTAINERS="myfoss-os-check-p5${live}" MOUNTED=$'vendor/org.running@3-abcdefabcdef\n'

  run --separate-stderr "${TEST_SHELL:-sh}" "${script}"

  [[ "${status}" -eq 0 ]]
  vendor="$(grep '^run .*vendor prune' "${DOCKER_LOG}")"
  [[ " ${vendor} " == *" org.running@3-abcdefabcdef "* ]]
}

# Covers: shared-store R36
@test "DRY_RUN asks the vendor prune to print only" {
  local own image vendor
  with_store
  pin "${work}/main" org.a 1

  run --separate-stderr env DRY_RUN=1 "${TEST_SHELL:-sh}" "${script}"

  vendor="$(grep '^run .*vendor prune' "${DOCKER_LOG}")"
  [[ "${vendor}" == *"store --store /store vendor prune --dry-run --keep "* ]]
}

# Covers: shared-store R36
@test "unreadable pins in a live worktree remove no vendor folder, say so, do the rest and exit 1" {
  local own image
  with_store
  VOLUMES="myfoss-os-store
myfoss-os-build-obj${gone}"
  export VOLUMES
  pin "${work}/main" org.a 1
  mkdir -p "${work}/live one/vendor/kernel/org.bad"
  printf 'no version here\n' >"${work}/live one/vendor/kernel/org.bad/get.sh"

  run --separate-stderr "${TEST_SHELL:-sh}" "${script}"

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"volume myfoss-os-build-obj${gone}"* ]]
  [[ "$(untimed "${stderr}")" == *"prune-checkouts: cannot read the pins of ${work}/live one, so no vendor folder is removed"* ]]
  run ! grep -q 'vendor prune' "${DOCKER_LOG}"
  # The store's folders are still made for the tidy step, which still runs.
  grep -q 'tools.store --store /store init$' "${DOCKER_LOG}"
  grep -q 'tidy-cache-owners.sh keep' "${DOCKER_LOG}"
}

# Covers: shared-store R36
@test "a run volume and a tree volume whose process is gone are removed, the tree volume first" {
  local dead
  sh -c 'exit 0' &
  dead=$!
  wait "${dead}"
  export VOLUMES="myfoss-os-run-check-p${dead}${live}
myfoss-os-tree-check-p${dead}${live}
myfoss-os-run-check-p$$${live}
myfoss-os-tree-check-p$$${live}
myfoss-os-run-check-p${dead}${gone}"
  export IMAGES=""

  run --separate-stderr "${TEST_SHELL:-sh}" "${script}"

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "volume myfoss-os-run-check-p${dead}${gone}
volume myfoss-os-tree-check-p${dead}${live}
volume myfoss-os-run-check-p${dead}${live}" ]]
  [[ "$(<"${DOCKER_LOG}")" == "volume rm myfoss-os-run-check-p${dead}${gone}
volume rm myfoss-os-tree-check-p${dead}${live}
volume rm myfoss-os-run-check-p${dead}${live}" ]]
  [[ -z "$(untimed "${stderr}")" ]]
}

# Covers: shared-store R36
@test "DRY_RUN prints the run and tree volumes of gone processes and removes none" {
  local dead
  sh -c 'exit 0' &
  dead=$!
  wait "${dead}"
  export VOLUMES="myfoss-os-run-check-p${dead}${live}" IMAGES=""

  run --separate-stderr env DRY_RUN=1 "${TEST_SHELL:-sh}" "${script}"

  [[ "${output}" == "volume myfoss-os-run-check-p${dead}${live}" ]]
  [[ ! -s "${DOCKER_LOG}" ]]
}

# Covers: shared-store R36
@test "with no store volume no vendor folder is asked for and no container runs" {
  local own image
  with_store
  VOLUMES="myfoss-os-build-obj${live}"
  export VOLUMES

  run --separate-stderr "${TEST_SHELL:-sh}" "${script}"

  [[ "$(grep -c '^run ' "${DOCKER_LOG}")" -eq 0 ]]
}

# Covers: shared-store R37
@test "an image or a container none of Interfaces' names matches is reported and kept" {
  export VOLUMES="" CONTAINERS="myfoss-os-gate
myfoss-os-gate${live}
myfoss-os-check-config-p123${live}
myfoss-os-make-build-p5
myfoss-os-stray
other-container"
  export IMAGES="myfoss-os-dev
myfoss-os-dev-amd64${live}
myfoss-os-builder
ubuntu"

  run --separate-stderr "${TEST_SHELL:-sh}" "${script}"

  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
  [[ "$(untimed "${stderr}")" == "prune-checkouts: unknown container myfoss-os-stray
prune-checkouts: unknown image myfoss-os-builder" ]]
  [[ ! -s "${DOCKER_LOG}" ]]
}

# Covers: shared-store R37
@test "the names of Interfaces, with or without a suffix, are not unknown, and the store has none" {
  export VOLUMES="myfoss-os-store
myfoss-os-store${live}
myfoss-os-build-obj
myfoss-os-run-test-one-p9${live}
myfoss-os-tree-check-p9
myfoss-os-tidy-cache
myfoss-os-vendor-kernel-org.kernel.linux-6.1.2-0123456789ab" IMAGES=""

  run --separate-stderr "${TEST_SHELL:-sh}" "${script}"

  [[ "$(untimed "${stderr}" | grep unknown)" == "prune-checkouts: unknown volume myfoss-os-store${live}
prune-checkouts: unknown volume myfoss-os-tidy-cache
prune-checkouts: unknown volume myfoss-os-vendor-kernel-org.kernel.linux-6.1.2-0123456789ab" ]]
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
  export VOLUMES="" IMAGES=""

  run --separate-stderr "${TEST_SHELL:-sh}" "${script}"

  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
  [[ "$(untimed "${stderr}")" == "prune-checkouts: throwaway worktree left: ${work}/rules-bite-x
prune-checkouts: throwaway worktree left: ${work}/vibes-gate-abc" ]]
  [[ -d "${work}/vibes-gate-abc" ]]
}

# Covers: shared-store R39
@test "the run ends with the store's size against its cap, after everything else" {
  local own image
  with_store
  export SIZE_PRINTS=$'store 1.2 GB of 50 GB\n' RUN_PRINTS=$'tidy-cache owner gone-abc123\n'

  run --separate-stderr "${TEST_SHELL:-sh}" "${script}"

  [[ "${status}" -eq 0 ]]
  [[ "${lines[-1]}" == 'store 1.2 GB of 50 GB' ]]
  [[ "${lines[-2]}" == 'tidy-cache owner gone-abc123' ]]
  run grep -c 'tools.store --store /store size$' "${DOCKER_LOG}"
  [[ "${output}" -eq 1 ]]
}

# Covers: shared-store R39
@test "the size line is printed under DRY_RUN too, and with the cap that is set" {
  local own image
  with_store
  export SIZE_PRINTS=$'store 1.2 GB of 7 GB\n'

  run --separate-stderr env DRY_RUN=1 SOLIBRE_STORE_CAP_GB=7 "${TEST_SHELL:-sh}" "${script}"

  [[ "${lines[-1]}" == 'store 1.2 GB of 7 GB' ]]
  grep -q ' -e SOLIBRE_STORE_CAP_GB .*tools.store --store /store size$' "${DOCKER_LOG}"
}

# Covers: shared-store R39
@test "with no store volume there is no size line" {
  export VOLUMES="myfoss-os-build-obj" IMAGES=""

  run --separate-stderr "${TEST_SHELL:-sh}" "${script}"

  [[ -z "${output}" ]]
}
