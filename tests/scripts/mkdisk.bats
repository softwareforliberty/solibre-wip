# Covers: filesystem-hierarchy R12

setup() {
  work="$(mktemp -d)"
  mkdir -p "${work}/tmp"
  printf 'edition' >"${work}/edition.img"
  printf 'loader' >"${work}/loader.conf"
  printf 'boot' >"${work}/boot.efi"
  printf '%s boot/BOOT.EFI\n%s loader/loader.conf\n' \
    "${work}/boot.efi" "${work}/loader.conf" >"${work}/esp.map"
  out="${work}/disk.img"
}

teardown() {
  rm -rf "${work}"
}

mkdisk() {
  TMPDIR="${work}/tmp" "${TEST_SHELL:-sh}" scripts/mkdisk.sh "${out}" \
    boot-name main-name "${work}/esp.map" "$@"
}

@test "builds the disk and leaves no temporary file or folder" {
  run mkdisk "${work}/edition.img" editions/dev.img editions a b/c

  [[ "${status}" -eq 0 ]]
  [[ -s "${out}" ]]
  [[ ! -e "${out}.tmp" ]]
  [[ -z "$(ls -A "${work}/tmp")" ]]
}

@test "a missing edition image fails and leaves nothing behind" {
  run mkdisk "${work}/absent.img" editions/dev.img editions

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *"absent.img"* ]]
  [[ ! -e "${out}" ]]
  [[ ! -e "${out}.tmp" ]]
  [[ -z "$(ls -A "${work}/tmp")" ]]
}

@test "a failed build keeps the disk that was there" {
  printf 'earlier boot data' >"${out}"

  run mkdisk "${work}/absent.img" editions/dev.img editions

  [[ "${output}" == *"absent.img"* ]]
  [[ "$(cat "${out}")" == "earlier boot data" ]]
}

@test "a TERM signal removes the temporary file and folder" {
  # A dd that lingers, so the script is stopped while the disk is half built.
  # The shell runs the signal's trap once the command it waits for is done.
  mkdir "${work}/bin"
  printf '#!/bin/sh\nsleep 2\n' >"${work}/bin/dd"
  chmod +x "${work}/bin/dd"
  PATH="${work}/bin:${PATH}" TMPDIR="${work}/tmp" \
    "${TEST_SHELL:-sh}" scripts/mkdisk.sh "${out}" \
    boot-name main-name "${work}/esp.map" "${work}/edition.img" \
    editions/dev.img editions &
  pid=$!
  for _ in $(seq 50); do
    [[ -e "${out}.tmp" ]] && break
    sleep 0.2
  done
  [[ -e "${out}.tmp" ]]

  kill -TERM "${pid}"
  wait "${pid}" || true

  [[ ! -e "${out}.tmp" ]]
  [[ -z "$(ls -A "${work}/tmp")" ]]
}
