#!/usr/bin/env bash
#
# Boot the built kernel + initramfs headless under QEMU and check that our init
# comes up. Init is told to power off, so QEMU exits on its own; a watchdog
# kills it if boot hangs. Run from anywhere: scripts/smoke-test.sh

set -euo pipefail

readonly TIMEOUT="${TIMEOUT:-120}"
readonly CHECKS=(
  "kernel booted|Linux version"
  "init ran as PID 1|init: booted Linux"
  "init powered off|init: powering off"
)

out=""

cleanup() {
  rm -f -- "${out}"
}

#######################################
# Boot QEMU headless, sending the serial console to a file. A watchdog kills
# QEMU if it hasn't exited within TIMEOUT seconds.
# Globals:
#   TIMEOUT
# Arguments:
#   Path of the file to write the serial output to.
#######################################
boot() {
  local serial="$1" qemu_pid watchdog_pid
  qemu-system-x86_64 -machine q35 -cpu max -smp 2 -m 2G -no-reboot \
    -kernel build/bzImage -initrd build/initramfs.cpio \
    -append "console=ttyS0 panic=-1 poweroff" \
    -display none -serial "file:${serial}" -monitor none &
  qemu_pid=$!
  (
    sleep "${TIMEOUT}"
    kill "${qemu_pid}" 2>/dev/null
  ) &
  watchdog_pid=$!
  wait "${qemu_pid}" 2>/dev/null || true
  kill "${watchdog_pid}" 2>/dev/null || true
}

main() {
  cd -- "$(dirname -- "$0")/.."

  if [[ ! -f build/bzImage || ! -f build/initramfs.cpio ]]; then
    echo "build/bzImage or build/initramfs.cpio missing; run 'make build' first" >&2
    exit 1
  fi

  out="$(mktemp "${TMPDIR:-/tmp}/os-smoke.XXXXXX")"
  trap cleanup EXIT

  boot "${out}"

  echo "=== smoke test ==="
  local check label needle fail=0
  for check in "${CHECKS[@]}"; do
    label="${check%%|*}"
    needle="${check#*|}"
    if grep -qF -- "${needle}" "${out}"; then
      printf "  PASS  %s\n" "${label}"
    else
      printf "  FAIL  %s  (expected: %s)\n" "${label}" "${needle}"
      fail=1
    fi
  done

  if ((fail != 0)); then
    echo "--- serial output ---"
    cat -- "${out}"
    echo "SMOKE TEST FAILED"
    exit 1
  fi
  echo "all checks passed"
}

main "$@"
