#!/usr/bin/env bash
#
# Boot the built disk headless twice under QEMU, once through UEFI and once
# directly, and check the serial log of each. Both boots use one scratch copy
# of the disk, so the built disk and the firmware are never changed.
#
# Usage: scripts/smoke-test.sh
#
# BUILD_DIR is where the built files are (default: build), and TIMEOUT is the
# limit for each boot in seconds (default: 120).

set -euo pipefail

if ((BASH_VERSINFO[0] < 4 || (BASH_VERSINFO[0] == 4 && BASH_VERSINFO[1] < 4))); then
  echo "error: Bash 4.4 or later is required (brew install bash)" >&2
  exit 1
fi

readonly BUILD_DIR="${BUILD_DIR:-build}"
readonly TIMEOUT="${TIMEOUT:-120}"
HERE="$(cd -- "$(dirname -- "$0")" && pwd)"
readonly HERE
readonly QEMU_SH="${HERE}/qemu.sh"
readonly CMDLINE_FILE="${HERE}/../config/boot.cmdline"

# Each check is "label|needle". A needle that starts with "=" must be a whole
# line, and any other must appear in a line.
readonly UEFI_STOP='init: booted Solibre|init: error:|Kernel panic'
readonly UEFI_CHECKS=(
  "kernel booted|Linux version"
  "boot loader entry|init: boot loader entry: dev.efi"
  "edition mounted|init: mounted edition dev (erofs, read-only) at /system/current"
  "root listing|=init: / contains: applications components library system users virtual volumes"
  "library listing|=init: /library contains: caches logs settings state"
  "runtime listing|=init: /virtual/runtime contains: machine users"
  "root mount|init: mount / btrfs rw"
  "devices mount|init: mount /virtual/devices devtmpfs rw"
  "processes mount|init: mount /virtual/processes proc rw"
  "kernel mount|init: mount /virtual/kernel sysfs rw"
  "runtime mount|init: mount /virtual/runtime tmpfs rw"
  "edition mount|init: mount /system/current erofs ro"
  "boot partition mount|init: mount /system/boot vfat ro"
  "edition is read-only|init: write to /system/current refused: Read-only file system"
  "banner|init: booted Solibre dev on Linux"
)
# The mounts the edition init prints, in the order the kernel lists them.
readonly UEFI_MOUNTS="init: mount /virtual/devices devtmpfs rw
init: mount /virtual/processes proc rw
init: mount /virtual/kernel sysfs rw
init: mount / btrfs rw
init: mount /system/current erofs ro
init: mount /system/boot vfat ro
init: mount /virtual/runtime tmpfs rw"
readonly DIRECT_STOP='init: error:|Kernel panic'
readonly DIRECT_CHECKS=(
  "no boot loader entry|init: boot loader entry: none"
  "library listing|=init: /library contains: caches logs settings state"
  "banner|init: booted Solibre dev on Linux"
  "powers off|init: powering off"
)

scratch=""
qemu_pid=""
exited_on_own=0
failed=0

#######################################
# Stop QEMU if it is running, and remove the scratch files.
# Globals:
#   qemu_pid
#   scratch
#######################################
cleanup() {
  stop_qemu
  if [[ -n "${scratch}" ]]; then
    rm -rf -- "${scratch}"
  fi
}

#######################################
# Kill QEMU if it is running, and wait for it to end.
# Globals:
#   qemu_pid
#######################################
stop_qemu() {
  if [[ -n "${qemu_pid}" ]]; then
    kill "${qemu_pid}" 2>/dev/null || true
    wait "${qemu_pid}" 2>/dev/null || true
    qemu_pid=""
  fi
}

#######################################
# Exit with a message if a built file is missing.
# Globals:
#   BUILD_DIR
#######################################
require_artifacts() {
  local name
  for name in solibre.img bzImage initramfs.cpio; do
    if [[ ! -f "${BUILD_DIR}/${name}" ]]; then
      echo "${BUILD_DIR}/${name} missing; run 'make build' first" >&2
      exit 1
    fi
  done
}

#######################################
# Print the lines of a log that are complete, leaving out a last line that
# QEMU is still writing.
# Arguments:
#   Path of the log.
#######################################
complete_lines() {
  if [[ -n "$(tail -c 1 "$1")" ]]; then
    sed '$d' "$1"
  else
    cat -- "$1"
  fi
}

#######################################
# Start QEMU in the background and wait until it exits, a complete line of
# its serial log matches the stop pattern, or TIMEOUT runs out. Then stop it.
# Globals:
#   TIMEOUT
#   exited_on_own
#   qemu_pid
# Arguments:
#   The log to write, the stop pattern, and the qemu.sh arguments.
#######################################
boot() {
  local log="$1" stop="$2" deadline
  shift 2
  : >"${log}"
  "${QEMU_SH}" "$@" --serial "${log}" 2>>"${scratch}/qemu.err" &
  qemu_pid=$!
  deadline=$((SECONDS + TIMEOUT))
  exited_on_own=0
  while ((SECONDS < deadline)); do
    if ! kill -0 "${qemu_pid}" 2>/dev/null; then
      exited_on_own=1
      break
    fi
    if complete_lines "${log}" | grep -qE -- "${stop}"; then
      break
    fi
    sleep 0.2
  done
  stop_qemu
}

#######################################
# Print one check as PASS or FAIL, and note a failure.
# Globals:
#   failed
# Arguments:
#   The label, the needle and the log.
#######################################
run_check() {
  local label="$1" needle="$2" log="$3" found=1
  if [[ "${needle}" == =* ]]; then
    grep -qxF -- "${needle#=}" "${log}" && found=0
  else
    grep -qF -- "${needle}" "${log}" && found=0
  fi
  if ((found == 0)); then
    printf '  PASS  %s\n' "${label}"
  else
    printf '  FAIL  %s  (expected: %s)\n' "${label}" "${needle#=}"
    failed=1
  fi
}

#######################################
# Run the checks of a boot against its log, without its carriage returns.
# Arguments:
#   The log, then the checks.
#######################################
run_checks() {
  local log="$1" check
  shift
  tr -d '\r' <"${log}" >"${log}.text"
  for check in "$@"; do
    run_check "${check%%|*}" "${check#*|}" "${log}.text"
  done
  if grep -qF 'init: error:' "${log}.text"; then
    printf '  FAIL  no init error  (expected: no line with init: error:)\n'
    failed=1
  else
    printf '  PASS  no init error\n'
  fi
}

#######################################
# Check that the mount lines of a boot are exactly UEFI_MOUNTS, so a stray
# mount, such as efivarfs left mounted, is caught.
# Globals:
#   UEFI_MOUNTS
#   failed
# Arguments:
#   The log, which run_checks has already turned into <log>.text.
#######################################
check_mount_table() {
  local actual
  actual="$(grep '^init: mount ' "$1.text" || true)"
  if [[ "${actual}" == "${UEFI_MOUNTS}" ]]; then
    echo "  PASS  mount table"
  else
    printf '  FAIL  mount table  (expected: exactly %s)\n' \
      "$(tr '\n' ';' <<<"${UEFI_MOUNTS}")"
    failed=1
  fi
}

main() {
  require_artifacts
  "${QEMU_SH}" firmware >/dev/null || exit 1
  trap cleanup EXIT
  trap 'exit 1' HUP INT TERM
  scratch="$(mktemp -d "${TMPDIR:-/tmp}/solibre-smoke.XXXXXX")"
  cp -- "${BUILD_DIR}/solibre.img" "${scratch}/disk.img"

  echo "=== smoke test: UEFI boot ==="
  boot "${scratch}/uefi.log" "${UEFI_STOP}" uefi "${scratch}/disk.img" \
    --vars "${scratch}/vars.fd"
  run_checks "${scratch}/uefi.log" "${UEFI_CHECKS[@]}"
  check_mount_table "${scratch}/uefi.log"

  echo "=== smoke test: direct boot ==="
  boot "${scratch}/direct.log" "${DIRECT_STOP}" direct "${scratch}/disk.img" \
    --kernel "${BUILD_DIR}/bzImage" --initrd "${BUILD_DIR}/initramfs.cpio" \
    --cmdline-file "${CMDLINE_FILE}" --append poweroff
  run_checks "${scratch}/direct.log" "${DIRECT_CHECKS[@]}"
  if ((exited_on_own == 1)); then
    echo "  PASS  QEMU exits on its own"
  else
    echo "  FAIL  QEMU exits on its own  (expected: exit before TIMEOUT)"
    failed=1
  fi

  if ((failed != 0)); then
    echo "--- UEFI serial output ---"
    cat -- "${scratch}/uefi.log"
    echo "--- direct serial output ---"
    cat -- "${scratch}/direct.log"
    echo "SMOKE TEST FAILED"
    exit 1
  fi
  echo "all checks passed"
}

main "$@"
