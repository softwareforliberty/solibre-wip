# Covers: filesystem-hierarchy R12
# Covers: display-core R57

setup() {
  work="$(mktemp -d)"
  mkdir -p "${work}/tmp"
  printf 'edition' >"${work}/edition.img"
  printf 'loader' >"${work}/loader.conf"
  printf 'boot' >"${work}/boot.efi"
  printf '%s boot/BOOT.EFI\n%s loader/loader.conf\n' \
    "${work}/boot.efi" "${work}/loader.conf" >"${work}/esp.map"
  printf 'display scale=2\n' >"${work}/display.kdl"
  printf '%s a/display.kdl\n' "${work}/display.kdl" >"${work}/main.map"
  out="${work}/disk.img"
}

teardown() {
  rm -rf "${work}"
}

mkdisk() {
  TMPDIR="${work}/tmp" "${TEST_SHELL:-sh}" scripts/mkdisk.sh "${out}" \
    boot-name main-name "${work}/esp.map" "${work}/main.map" "$@"
}

# Restores the main partition of the disk into ${work}/restored, with the
# owners and modes it holds.
restore_main() {
  mkdir "${work}/restored"
  dd if="${out}" of="${work}/main.img" bs=1048576 skip=129 count=512 \
    status=none
  btrfs restore --metadata "${work}/main.img" "${work}/restored" >/dev/null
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
    boot-name main-name "${work}/esp.map" "${work}/main.map" \
    "${work}/edition.img" editions/dev.img editions a &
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

@test "puts each file of the main file map at its place, mode 0644, in the folders it is given" {
  placed=library/settings/machine/org.solibre.display/display.kdl
  printf '%s %s\n' "${work}/display.kdl" "${placed}" >"${work}/main.map"

  run mkdisk "${work}/edition.img" editions/dev.img editions library \
    library/settings library/settings/machine \
    library/settings/machine/org.solibre.display

  [[ "${status}" -eq 0 ]]
  restore_main
  cmp "${work}/restored/${placed}" "${work}/display.kdl"
  [[ "$(stat -c '%a %u %g' "${work}/restored/${placed}")" == "644 0 0" ]]
  [[ "$(stat -c '%a' "${work}/restored/library/settings/machine")" == 755 ]]
}

@test "an empty main file map adds no file" {
  : >"${work}/main.map"

  run mkdisk "${work}/edition.img" editions/dev.img editions library

  [[ "${status}" -eq 0 ]]
  restore_main
  run find "${work}/restored/library" -mindepth 1
  [[ -z "${output}" ]]
}

@test "a main file map that names a missing source fails and leaves nothing behind" {
  printf '%s a/x\n' "${work}/absent.kdl" >"${work}/main.map"

  run mkdisk "${work}/edition.img" editions/dev.img editions a

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *"absent.kdl"* ]]
  [[ ! -e "${out}" ]]
  [[ ! -e "${out}.tmp" ]]
  [[ -z "$(ls -A "${work}/tmp")" ]]
}
