# Covers: filesystem-hierarchy R35, R36, R37
#
# The smoke test runs against a fake `brew` and a fake QEMU. The fake QEMU
# writes a scripted serial log, records its command line and its pid, and
# either exits (a direct boot) or waits to be stopped (a UEFI boot).

setup() {
  work="$(mktemp -d)"
  fake="${work}/fake"
  mkdir -p "${work}/bin" "${work}/tmp" "${fake}" "${work}/build" \
    "${work}/prefix/share/qemu"
  printf 'code' >"${work}/prefix/share/qemu/edk2-x86_64-code.fd"
  printf 'vars' >"${work}/prefix/share/qemu/edk2-i386-vars.fd"
  printf 'disk' >"${work}/build/solibre.img"
  printf 'kernel' >"${work}/build/bzImage"
  printf 'initramfs' >"${work}/build/initramfs.cpio"
  cat >"${work}/bin/brew" <<BREW
#!/bin/sh
[ -z "\${FAKE_BREW_FAILS:-}" ] || exit 1
echo "${work}/prefix"
BREW
  cat >"${work}/bin/qemu-system-x86_64" <<'QEMU'
#!/bin/sh
for arg in "$@"; do
  case "${arg}" in
    file:*) serial="${arg#file:}" ;;
    -kernel) mode=direct ;;
    file=*,if=none,*) disk="${arg#file=}"; disk="${disk%%,*}" ;;
  esac
done
mode="${mode:-uefi}"
echo "${mode} $*" >>"${FAKE_DIR}/invocations"
echo "$$" >"${FAKE_DIR}/${mode}.pid"
printf 'written by a boot' >>"${disk}"
if [ "${mode}" = direct ]; then
  cat "${FAKE_DIR}/direct.log" >"${serial}"
  [ -z "${FAKE_DIRECT_HANGS:-}" ] || exec sleep 30
  exit 0
fi
cat "${FAKE_DIR}/uefi.log" >"${serial}"
if [ -n "${FAKE_UEFI_SLOW_TAIL:-}" ]; then
  # The stop line arrives in two pieces, a second apart.
  printf 'init: booted Solibre' >>"${serial}"
  sleep 1
  printf ' dev on Linux 7.3.3 x86_64\n' >>"${serial}"
fi
exec sleep 30
QEMU
  chmod +x "${work}/bin/brew" "${work}/bin/qemu-system-x86_64"
  PATH="${work}/bin:${PATH}"
  export FAKE_DIR="${fake}" TMPDIR="${work}/tmp" BUILD_DIR="${work}/build"
  write_good_logs
}

teardown() {
  for pidfile in "${fake}"/*.pid; do
    [[ -e "${pidfile}" ]] && kill "$(cat "${pidfile}")" 2>/dev/null || true
  done
  rm -rf "${work}"
}

# Fails when the process whose pid is in the file $1 is still running.
process_gone() {
  ! kill -0 "$(cat "$1")" 2>/dev/null
}

write_good_logs() {
  {
    cat <<'LOG'
[    0.000000] Linux version 7.3.3 (solibre@solibre)
init: early boot for edition dev
init: boot loader entry: dev.efi
init: mounted edition dev (erofs, read-only) at /system/current
init: / contains: applications components library system users virtual volumes
init: /library contains: caches logs settings state
init: /virtual/runtime contains: machine users
LOG
    # The mounts, as "path type mode" in the order the kernel lists them.
    while read -r path type mode; do
      printf 'init: mount %s %s %s\n' "${path}" "${type}" "${mode}"
    done <<'MOUNTS'
/virtual/devices devtmpfs rw
/virtual/processes proc rw
/virtual/kernel sysfs rw
/ btrfs rw
/system/current erofs ro
/system/boot vfat ro
/virtual/runtime tmpfs rw
MOUNTS
    cat <<'LOG'
init: write to /system/current refused: Read-only file system
LOG
  } >"${fake}/uefi.log"
  printf 'init: booted Solibre dev on Linux 7.3.3 x86_64\n' \
    >>"${fake}/uefi.log"
  cat >"${fake}/direct.log" <<'LOG'
[    0.000000] Linux version 7.3.3 (solibre@solibre)
init: boot loader entry: none
init: /library contains: caches logs settings state
init: booted Solibre dev on Linux 7.3.3 x86_64
init: powering off
LOG
}

@test "passes when every check finds its line" {
  run scripts/smoke-test.sh

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"  PASS  "* ]]
  [[ "${output}" != *"FAIL"* ]]
  [[ "${output}" == *"all checks passed" ]]
}

@test "boots twice on a scratch copy and never changes the built disk" {
  run scripts/smoke-test.sh

  [[ "$(wc -l <"${fake}/invocations" | tr -d ' ')" -eq 2 ]]
  [[ "$(cat "${work}/build/solibre.img")" == disk ]]
  grep -q 'pflash' "${fake}/invocations"
  grep -q '^direct .* poweroff' "${fake}/invocations"
  [[ "$(cat "${work}/prefix/share/qemu/edk2-x86_64-code.fd")" == code ]]
}

@test "removes its scratch files and leaves no QEMU running" {
  run scripts/smoke-test.sh

  [[ -z "$(ls -A "${work}/tmp")" ]]
  process_gone "${fake}/uefi.pid"
}

@test "a missing line fails with its label, the log and the verdict" {
  grep -v 'mount /system/boot' "${fake}/uefi.log" >"${fake}/uefi.new"
  mv "${fake}/uefi.new" "${fake}/uefi.log"

  run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  "*"(expected: init: mount /system/boot vfat ro)"* ]]
  [[ "${output}" == *"[    0.000000] Linux version 7.3.3"* ]]
  [[ "${output}" == *"SMOKE TEST FAILED" ]]
}

@test "a listing with an extra name does not pass" {
  sed -i.bak 's|^init: / contains: .*|& extra|' "${fake}/uefi.log"

  run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  "* ]]
}

@test "a mount besides the seven fails the boot" {
  sed -i.bak 's|^init: mount /system/boot vfat ro|&\
init: mount /virtual/kernel/firmware/efi/efivars efivarfs rw|' \
    "${fake}/uefi.log"

  run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  mount table  (expected: exactly init: mount "* ]]
}

@test "the mounts out of the kernel's order fail the boot" {
  grep -v 'mount /virtual/devices' "${fake}/uefi.log" >"${fake}/uefi.new"
  printf 'init: mount /virtual/devices devtmpfs rw\n' >>"${fake}/uefi.new"
  mv "${fake}/uefi.new" "${fake}/uefi.log"

  run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  mount table  (expected: exactly init: mount "* ]]
}

@test "an init error line fails the boot" {
  printf 'init: error: cannot mount tmpfs\n' >>"${fake}/uefi.log"

  run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"SMOKE TEST FAILED" ]]
}

@test "a kernel panic stops the direct boot at once and fails" {
  printf 'Kernel panic - not syncing: boom\n' >"${fake}/direct.log"
  local start="${SECONDS}"

  FAKE_DIRECT_HANGS=1 TIMEOUT=30 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"SMOKE TEST FAILED" ]]
  ((SECONDS - start < 15))
  process_gone "${fake}/direct.pid"
}

@test "an init error stops the UEFI boot at once" {
  head -n -1 "${fake}/uefi.log" >"${fake}/uefi.new"
  printf 'init: error: cannot mount tmpfs\n' >>"${fake}/uefi.new"
  mv "${fake}/uefi.new" "${fake}/uefi.log"
  local start="${SECONDS}"

  TIMEOUT=30 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  ((SECONDS - start < 15))
  process_gone "${fake}/uefi.pid"
}

@test "the direct boot fails when QEMU does not exit on its own" {
  FAKE_DIRECT_HANGS=1 TIMEOUT=2 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  QEMU exits on its own"* ]]
}

@test "waits for the stop line to end before stopping QEMU" {
  # The stop line arrives in two pieces, so a stop on the first piece would
  # leave 'init: booted Solibre' without 'dev on Linux'.
  head -n -1 "${fake}/uefi.log" >"${fake}/uefi.new"
  mv "${fake}/uefi.new" "${fake}/uefi.log"

  FAKE_UEFI_SLOW_TAIL=1 run scripts/smoke-test.sh

  [[ "${status}" -eq 0 ]]
}

@test "a boot that never reaches its last line stops at the timeout" {
  : >"${fake}/uefi.log"

  TIMEOUT=2 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"SMOKE TEST FAILED" ]]
  process_gone "${fake}/uefi.pid"
}

@test "a missing artifact names the file and starts no boot" {
  rm "${work}/build/initramfs.cpio"

  run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == "${work}/build/initramfs.cpio missing; run 'make build' first" ]]
  [[ ! -e "${fake}/invocations" ]]
}

@test "each artifact is checked" {
  for name in solibre.img bzImage; do
    mv "${work}/build/${name}" "${work}/${name}.away"

    run scripts/smoke-test.sh

    [[ "${status}" -eq 1 ]]
    [[ "${output}" == "${work}/build/${name} missing; run 'make build' first" ]]
    mv "${work}/${name}.away" "${work}/build/${name}"
  done
}

@test "missing firmware stops before QEMU starts" {
  FAKE_BREW_FAILS=1 run scripts/smoke-test.sh

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == "error: UEFI firmware not found: "* ]]
  [[ ! -e "${fake}/invocations" ]]
}

@test "a missing variable template stops before QEMU starts" {
  rm "${work}/prefix/share/qemu/edk2-i386-vars.fd"

  run scripts/smoke-test.sh

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == "error: UEFI firmware not found: looked for ${work}/prefix/share/qemu/edk2-i386-vars.fd" ]]
  [[ ! -e "${fake}/invocations" ]]
}
