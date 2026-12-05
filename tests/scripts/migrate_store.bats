# Covers: shared-store R5, R40
#
# scripts/migrate-store against a stand-in `docker`, which lists the volumes in
# VOLUMES, answers `docker system df -v` with the sizes in SIZES (a `name size`
# a line), logs every other call, and keeps containers as files. The script
# runs in a scratch checkout that is a linked worktree, so it has a suffix.

# Each case exports its variables for the stand-in the script runs.
# shellcheck disable=SC2030,SC2031
bats_require_minimum_version 1.5.0

setup() {
  work="$(mktemp -d)"
  mkdir -p "${work}/bin" "${work}/repo/scripts" "${work}/containers" "${work}/tmp"
  for file in migrate-store checkout-suffix.sh vendor-folders.sh \
    container-name.sh cleanup.sh; do
    cp "${BATS_TEST_DIRNAME}/../../scripts/${file}" "${work}/repo/scripts/"
  done
  printf 'gitdir: elsewhere\n' >"${work}/repo/.git"
  script="${work}/repo/scripts/migrate-store"
  own="$(sh "${work}/repo/scripts/checkout-suffix.sh" "${work}/repo")"
  cat >"${work}/bin/docker" <<'DOCKER'
#!/bin/sh
case "$1 $2" in
  "volume ls") printf '%s\n' "${VOLUMES:-}" ;;
  "image ls") printf '%s\n' "${IMAGES:-}" ;;
  "system df")
    printf 'Images space usage:\n\nREPOSITORY   TAG   IMAGE ID   SIZE\n\n'
    printf 'Local Volumes space usage:\n\nVOLUME NAME   LINKS   SIZE\n'
    printf '%s\n' "${SIZES:-}" | while read -r name size; do
      [ -z "${name}" ] || printf '%s   0   %s\n' "${name}" "${size}"
    done
    printf '\nBuild cache usage: 0B\n' ;;
  "run --rm")
    printf '%s\n' "$*" >>"${DOCKER_LOG}"
    for arg; do name=${arg}; [ "${prev:-}" != --name ] || break; prev=${arg}; done
    : >"${CONTAINERS_DIR}/${name}"
    if [ -n "${RUN_HANGS:-}" ]; then
      case "$*" in *":/old:ro "*)
        printf '%s' "$$" >"${RUN_HANGS}"
        sleep 30 >/dev/null 2>&1 &
        trap 'kill $!; rm -f "${CONTAINERS_DIR}/${name}"; exit 143' TERM INT
        wait $! ;;
      esac
    fi
    case "$*" in
      *":/old:ro "*) [ -z "${COPY_FAILS:-}" ] || { rm -f "${CONTAINERS_DIR}/${name}"; exit 1; } ;;
      *) ;;
    esac
    rm -f "${CONTAINERS_DIR}/${name}" ;;
  "container ls") ls "${CONTAINERS_DIR}" ;;
  "container rm") rm -f "${CONTAINERS_DIR}/$4" ;;
  "container inspect") [ -e "${CONTAINERS_DIR}/$3" ] ;;
  "volume rm")
    printf '%s\n' "$*" >>"${DOCKER_LOG}"
    for name; do :; done
    case " ${RM_FAILS:-} " in
      *" ${name} "*) echo "docker: cannot remove ${name}" >&2; exit 1 ;;
    esac
    printf '%s\n' "${name}" ;;
  *) printf '%s\n' "$*" >>"${DOCKER_LOG}" ;;
esac
DOCKER
  chmod +x "${work}/bin/docker"
  PATH="${work}/bin:${PATH}"
  export DOCKER_LOG="${work}/docker.log" CONTAINERS_DIR="${work}/containers"
  export TMPDIR="${work}/tmp"
  : >"${DOCKER_LOG}"
  export IMAGES="myfoss-os-dev${own}"
  export VOLUMES="myfoss-os-vendor-kernel-org.kernel.linux${own}
myfoss-os-vendor-fonts-me.rsms.inter${own}
myfoss-os-vendor-kernel-org.kernel.linux-other-123456
myfoss-os-vendor-kernel-org.kernel.linux
myfoss-os-vendor-libraries-org.freetype-2.15.0-042b5d9d19aa
myfoss-os-ccache
myfoss-os-tidy-cache
myfoss-os-store
myfoss-os-build-obj${own}
unrelated"
  export SIZES="myfoss-os-vendor-kernel-org.kernel.linux${own} 1GB
myfoss-os-vendor-fonts-me.rsms.inter${own} 500MB
myfoss-os-vendor-kernel-org.kernel.linux-other-123456 2GB
myfoss-os-vendor-kernel-org.kernel.linux 1GB
myfoss-os-vendor-libraries-org.freetype-2.15.0-042b5d9d19aa 100MB
myfoss-os-ccache 5GB
myfoss-os-tidy-cache 50MB
myfoss-os-store 30GB
myfoss-os-build-obj${own} 40GB
unrelated 9GB"
  unset RUN_HANGS COPY_FAILS RM_FAILS
}

teardown() {
  rm -rf "${work}"
}

# Prints what the run left behind: containers and files under TMPDIR.
leftovers() {
  ls -A "${CONTAINERS_DIR}"
  ls -A "${TMPDIR}"
}

# Covers: shared-store R40
@test "with no option it lists the names of the base's layout with their sizes, sorted, then the total, and removes nothing" {
  run --separate-stderr "${script}"

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "volume myfoss-os-ccache 5GB
volume myfoss-os-tidy-cache 50MB
volume myfoss-os-vendor-fonts-me.rsms.inter${own} 500MB
volume myfoss-os-vendor-kernel-org.kernel.linux 1GB
volume myfoss-os-vendor-kernel-org.kernel.linux-other-123456 2GB
volume myfoss-os-vendor-kernel-org.kernel.linux${own} 1GB
volume myfoss-os-vendor-libraries-org.freetype-2.15.0-042b5d9d19aa 100MB
total 9.65GB" ]]
  [[ ! -s "${DOCKER_LOG}" ]]
}

# Covers: shared-store R40
@test "a Docker with none of them lists only a total of nothing" {
  export VOLUMES="myfoss-os-store" SIZES="myfoss-os-store 1GB"

  run --separate-stderr "${script}"

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "total 0B" ]]
}

# Covers: shared-store R40
@test "--remove removes this checkout's vendor volumes and the volumes by pin, and says so" {
  run --separate-stderr "${script}" --remove

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"total 9.65GB
removed volume myfoss-os-vendor-fonts-me.rsms.inter${own}
removed volume myfoss-os-vendor-kernel-org.kernel.linux${own}
removed volume myfoss-os-vendor-libraries-org.freetype-2.15.0-042b5d9d19aa" ]]
  [[ "$(<"${DOCKER_LOG}")" == "volume rm myfoss-os-vendor-fonts-me.rsms.inter${own}
volume rm myfoss-os-vendor-kernel-org.kernel.linux${own}
volume rm myfoss-os-vendor-libraries-org.freetype-2.15.0-042b5d9d19aa" ]]
}

# Covers: shared-store R40
@test "--remove --other-checkouts removes the rest too, and the tidy cache after its files are copied into the store's" {
  run --separate-stderr "${script}" --remove --other-checkouts

  [[ "${status}" -eq 0 ]]
  for name in myfoss-os-ccache myfoss-os-tidy-cache \
    myfoss-os-vendor-kernel-org.kernel.linux \
    myfoss-os-vendor-kernel-org.kernel.linux-other-123456; do
    [[ "${output}" == *"removed volume ${name}"* ]]
    grep -qx "volume rm ${name}" "${DOCKER_LOG}"
  done
  run ! grep -q -e 'volume rm myfoss-os-store' -e 'volume rm unrelated' -e 'build-obj' "${DOCKER_LOG}"
  local copy_line rm_line
  mapfile -t runs < <(grep '^run ' "${DOCKER_LOG}")
  [[ "${#runs[@]}" -eq 2 ]]
  [[ "${runs[0]}" == "run --rm --network none --name myfoss-os-migrate-store-"*"-p"*"${own} -v myfoss-os-store:/store -v ${work}/repo:/os:ro -w /os myfoss-os-dev${own} /opt/solibre-python/bin/python -m tools.store --store /store init" ]]
  [[ "${runs[1]}" == "run --rm --network none --name myfoss-os-migrate-store-"*"-p"*"${own} -v myfoss-os-tidy-cache:/old:ro --mount type=volume,src=myfoss-os-store,dst=/tidy-cache,volume-subpath=tidy-cache -w /old myfoss-os-dev${own} sh -c "* ]]
  copy_line="$(grep -n '^run .*:/old:ro' "${DOCKER_LOG}" | cut -d: -f1)"
  rm_line="$(grep -n '^volume rm myfoss-os-tidy-cache$' "${DOCKER_LOG}" | cut -d: -f1)"
  [[ "${copy_line}" -lt "${rm_line}" ]]
}

# Covers: shared-store R40
@test "a tidy cache that could not be copied is kept, and the run fails after the others went" {
  export COPY_FAILS=1

  run --separate-stderr "${script}" --remove --other-checkouts

  [[ "${status}" -eq 1 ]]
  [[ "${stderr}" == *"migrate-store: could not copy myfoss-os-tidy-cache into the store, so it is kept"* ]]
  run ! grep -q 'volume rm myfoss-os-tidy-cache' "${DOCKER_LOG}"
  grep -qx 'volume rm myfoss-os-ccache' "${DOCKER_LOG}"
  [[ -z "$(leftovers)" ]]
}

# Covers: shared-store R40
@test "with no image of this checkout the tidy cache is kept and that is said" {
  export IMAGES=""

  run --separate-stderr "${script}" --remove --other-checkouts

  [[ "${status}" -eq 1 ]]
  [[ "${stderr}" == *"migrate-store: no image myfoss-os-dev${own}, so myfoss-os-tidy-cache is kept"* ]]
  run ! grep -q -e 'volume rm myfoss-os-tidy-cache' -e '^run ' "${DOCKER_LOG}"
}

# Covers: shared-store R40
@test "a volume that can't be removed doesn't stop the others, and the exit status says so" {
  export RM_FAILS="myfoss-os-vendor-fonts-me.rsms.inter${own}"

  run --separate-stderr "${script}" --remove

  [[ "${status}" -eq 1 ]]
  [[ "${output}" != *"removed volume myfoss-os-vendor-fonts-me.rsms.inter${own}"* ]]
  [[ "${output}" == *"removed volume myfoss-os-vendor-kernel-org.kernel.linux${own}"* ]]
  [[ "${stderr}" == *"cannot remove myfoss-os-vendor-fonts-me.rsms.inter${own}"* ]]
}

# Covers: shared-store R40
@test "any other argument prints the usage and exits 2, doing nothing" {
  local arguments
  for arguments in "--other-checkouts" "--remove --other-checkouts --remove" "--bogus" "x" "--remove x"; do
    # shellcheck disable=SC2086 # The words are separate arguments.
    run --separate-stderr "${script}" ${arguments}
    [[ "${status}" -eq 2 ]]
    [[ -z "${output}" ]]
    [[ "${stderr}" == "usage: scripts/migrate-store [--remove [--other-checkouts]]" ]]
  done
  [[ ! -s "${DOCKER_LOG}" ]]
}

# Covers: shared-store R3
@test "the migration never runs the disk floor" {
  run grep -c 'disk-floor' "${script}"
  [[ "${output}" -eq 0 ]]
}

# Covers: shared-store R4, R5
@test "a run that passes leaves no container and no file" {
  run "${script}" --remove --other-checkouts
  [[ "${status}" -eq 0 ]]
  [[ -z "$(leftovers)" ]]
}

# Covers: shared-store R4, R5
@test "a run that fails leaves no container and no file" {
  export COPY_FAILS=1
  run "${script}" --remove --other-checkouts
  [[ "${status}" -eq 1 ]]
  [[ -z "$(leftovers)" ]]
}

# Covers: shared-store R4, R5, R6
@test "INT and TERM, with the copy's container started, remove it and end with 130 and 143" {
  local signal expected
  for signal in INT:130 TERM:143; do
    expected="${signal#*:}"
    rm -f "${work}/docker.pid"
    # A background job ignores INT, which a script can't then trap, so the
    # launcher restores it before it starts the script.
    RUN_HANGS="${work}/docker.pid" python3 -c 'import os, signal, sys
signal.signal(signal.SIGINT, signal.SIG_DFL)
os.execvp(sys.argv[1], sys.argv[1:])' "${script}" --remove --other-checkouts >/dev/null 2>&1 &
    pid=$!
    for _ in $(seq 100); do
      [[ -s "${work}/docker.pid" ]] && break
      sleep 0.1
    done
    [[ -s "${work}/docker.pid" ]]
    kill -"${signal%:*}" "${pid}" "$(cat "${work}/docker.pid")"
    status=0
    wait "${pid}" || status=$?
    [[ "${status}" -eq "${expected}" ]]
    [[ -z "$(leftovers)" ]]
  done
}
