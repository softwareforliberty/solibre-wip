#!/usr/bin/env bash
# Boot the built kernel + initramfs headless under QEMU and check that our init
# comes up. Init is told to power off, so QEMU exits on its own; a watchdog
# kills it if boot hangs. Run from anywhere: scripts/smoke-test.sh
set -u

cd "$(dirname "$0")/.."

if [ ! -f build/bzImage ] || [ ! -f build/initramfs.cpio ]; then
    echo "build/bzImage or build/initramfs.cpio missing; run 'make build' first" >&2
    exit 1
fi

OUT=$(mktemp "${TMPDIR:-/tmp}/os-smoke.XXXXXX")
trap 'rm -f "$OUT"' EXIT
TIMEOUT=${TIMEOUT:-120}

qemu-system-x86_64 -machine q35 -cpu max -smp 2 -m 2G -no-reboot \
    -kernel build/bzImage -initrd build/initramfs.cpio \
    -append "console=ttyS0 panic=-1 poweroff" \
    -display none -serial "file:$OUT" -monitor none &
QPID=$!
( sleep "$TIMEOUT"; kill "$QPID" 2>/dev/null ) &
WPID=$!
wait "$QPID" 2>/dev/null
kill "$WPID" 2>/dev/null

checks=(
    "kernel booted|Linux version"
    "init ran as PID 1|init: booted Linux"
    "init powered off|init: powering off"
)

echo "=== smoke test ==="
fail=0
for check in "${checks[@]}"; do
    label="${check%%|*}"
    needle="${check#*|}"
    if grep -qF "$needle" "$OUT"; then
        printf "  PASS  %s\n" "$label"
    else
        printf "  FAIL  %s  (expected: %s)\n" "$label" "$needle"
        fail=1
    fi
done

if [ "$fail" -ne 0 ]; then
    echo "--- serial output ---"
    cat "$OUT"
    echo "SMOKE TEST FAILED"
    exit 1
fi
echo "all checks passed"
