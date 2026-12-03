# Covers: shared-store R4, R5, R11, R12, R13, R47
#
# Filling the vendor folders against a stand-in `docker`, which logs every
# call; for a container started with no network (the listing) prints the
# folders after `vendor missing` that aren't in SEALED, one a line, and for
# any other container (the fill) hangs when DOCKER_RUN_HANGS is set and
# fails when DOCKER_RUN_FAILS is set. A container exists, as a file, while
# its run lasts.

# Each case exports its variables for the script and the stand-ins.
# shellcheck disable=SC2030,SC2031
bats_require_minimum_version 1.5.0

setup() {
  work="$(mktemp -d)"
  script="${BATS_TEST_DIRNAME}/../../scripts/fill-vendor.sh"
  mkdir -p "${work}/bin" "${work}/containers" "${work}/tmp"
  cat >"${work}/bin/docker" <<'DOCKER'
#!/bin/sh
printf '%s\n' "$*" >>"${DOCKER_LOG}"
case "$1 $2" in
  "run --rm") ;;
  "container ls") ls "${CONTAINERS_DIR}"; exit 0 ;;
  "container rm") rm -f "${CONTAINERS_DIR}/$4"; exit 0 ;;
  "container inspect") [ -e "${CONTAINERS_DIR}/$3" ]; exit ;;
  *) exit 1 ;;
esac
prev=
for arg; do
  [ "${prev}" != --name ] || name=${arg}
  prev=${arg}
done
: >"${CONTAINERS_DIR}/${name}"
case " $* " in
  *" --network none "*)
    listing=
    for arg; do
      if [ -n "${listing}" ]; then
        case " ${SEALED:-} " in
          *" ${arg} "*) ;;
          *) printf '%s\n' "${arg}" ;;
        esac
      fi
      [ "${arg}" != missing ] || listing=1
    done
    ;;
  *)
    if [ -n "${DOCKER_RUN_HANGS:-}" ]; then
      printf '%s' "$$" >"${work}/docker.pid"
      sleep 30 >/dev/null 2>&1 &
      trap 'kill $!; exit 143' TERM INT
      wait $!
    fi
    if [ -n "${DOCKER_RUN_FAILS:-}" ]; then
      exit 1
    fi
    ;;
esac
rm -f "${CONTAINERS_DIR}/${name}"
DOCKER
  chmod +x "${work}/bin/docker"
  PATH="${work}/bin:${PATH}"
  export DOCKER_LOG="${work}/docker.log"
  export CONTAINERS_DIR="${work}/containers" work
  export TMPDIR="${work}/tmp"
  : >"${DOCKER_LOG}"
  unset SEALED DOCKER_RUN_HANGS DOCKER_RUN_FAILS
}

teardown() {
  rm -rf "${work}"
}

# Prints the stand-in's logged lines that start a container.
containers_started() {
  grep '^run ' "${DOCKER_LOG}" || true
}

# Prints what the run left: containers and files under TMPDIR.
leftovers() {
  ls -A "${CONTAINERS_DIR}"
  ls -A "${TMPDIR}"
}

# Covers: shared-store R11, R47
@test "the listing container has no network and mounts the store, asking which folders are missing" {
  run sh "${script}" img vendor/a a@1-aaa vendor/b b@2-bbb
  [[ "${status}" -eq 0 ]]
  listing="$(containers_started | head -n 1)"
  [[ "${listing}" == "run --rm --network none --name myfoss-os-fill-vendor-list-p"* ]]
  [[ "${listing}" == *" -v myfoss-os-store:/store "* ]]
  [[ "${listing}" != *"volume-subpath"* ]]
  [[ "${listing}" == *" img /opt/solibre-python/bin/python -m tools.store --store /store vendor missing a@1-aaa b@2-bbb" ]]
}

# Covers: shared-store R11
@test "the fill mounts the checkout and the store, and no vendor folder, for the missing ones only" {
  SEALED="a@1-aaa"
  export SEALED
  run sh "${script}" img vendor/a a@1-aaa vendor/b b@2-bbb
  [[ "${status}" -eq 0 ]]
  [[ "$(containers_started | wc -l)" -eq 2 ]]
  fill="$(containers_started | tail -n 1)"
  [[ "${fill}" == "run --rm --name myfoss-os-fill-vendor-fill-p"* ]]
  [[ "${fill}" == *" -v myfoss-os-store:/store "* ]]
  [[ "${fill}" != *"volume-subpath"* ]]
  [[ "${fill}" != *"/src"* ]]
  [[ "${fill}" == *" img make -C /os _vendor VENDOR_FILL=vendor/b=b@2-bbb" ]]
}

# Covers: shared-store R11, R47
@test "with every folder in the store no second container starts" {
  SEALED="a@1-aaa b@2-bbb"
  export SEALED
  run sh "${script}" img vendor/a a@1-aaa vendor/b b@2-bbb
  [[ "${status}" -eq 0 ]]
  [[ "$(containers_started | wc -l)" -eq 1 ]]
  [[ -z "${output}" ]]
}

# Covers: shared-store R11
@test "the fill is online: it names no network option" {
  run sh "${script}" img vendor/a a@1-aaa
  [[ "${status}" -eq 0 ]]
  [[ "$(containers_started | tail -n 1)" != *"--network"* ]]
}

@test "an odd number of folder arguments is a usage error" {
  run --separate-stderr sh "${script}" img vendor/a
  [[ "${status}" -eq 2 ]]
  [[ "${stderr}" == "usage: fill-vendor.sh <image> [<package dir> <folder>]..." ]]
}

# Covers: shared-store R4, R5
@test "a run that passes leaves no container and no file" {
  run sh "${script}" img vendor/a a@1-aaa
  [[ "${status}" -eq 0 ]]
  [[ -z "$(leftovers)" ]]
}

# Covers: shared-store R4, R5
@test "a run whose fill fails ends with 1 and leaves no container and no file" {
  export DOCKER_RUN_FAILS=1
  run sh "${script}" img vendor/a a@1-aaa
  [[ "${status}" -eq 1 ]]
  [[ -z "$(leftovers)" ]]
}

# Covers: shared-store R4, R5, R6
@test "INT and TERM, once the fill has started, remove it and end with 130 and 143" {
  local signal expected
  export DOCKER_RUN_HANGS=1
  for signal in INT:130 TERM:143; do
    expected="${signal#*:}"
    rm -f "${work}/docker.pid"
    # A background job ignores INT, which a script can't then trap, so the
    # launcher restores it before it starts the script.
    python3 -c 'import os, signal, sys
signal.signal(signal.SIGINT, signal.SIG_DFL)
os.execvp(sys.argv[1], sys.argv[1:])' sh "${script}" img vendor/a a@1-aaa &
    pid=$!
    while [[ ! -s "${work}/docker.pid" ]]; do sleep 0.1; done
    kill -"${signal%:*}" "${pid}" "$(cat "${work}/docker.pid")"
    status=0
    wait "${pid}" || status=$?
    [[ "${status}" -eq "${expected}" ]]
    [[ -z "$(leftovers)" ]]
  done
}
