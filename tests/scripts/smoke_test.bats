# Covers: filesystem-hierarchy R35, R36, R37; console-shell R37
#
# The smoke test runs against a fake `brew` and a fake QEMU. The fake QEMU
# records its command line and its pid. A direct boot writes a scripted
# serial log and exits. A UEFI boot writes the log and a prompt on the FIFOs,
# then answers what the test types from a script, like the shell would, and
# writes what it read to ${FAKE_DIR}/typed.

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
#!/usr/bin/env bash
for arg in "$@"; do
  case "${arg}" in
    file:*) serial="${arg#file:}" ;;
    pipe:*) pipe="${arg#pipe:}" ;;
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
# The UEFI boot: the log, a prompt, then a scripted shell over the FIFOs.
exec 3>"${pipe}.out"
cat "${FAKE_DIR}/uefi.log" >&3
[ -z "${FAKE_NO_PROMPT:-}" ] || exec sleep 30
exec 4<"${pipe}.in"
prompt=$'\033[?2004hbash-5.3# '
printf '%s' "${prompt}" >&3
buf=""
# Answers with a line, or with "wrong" for the one input FAKE_BAD names.
reply() {
  local text="$1"
  sleep "${FAKE_DELAY:-0}"
  [[ -z "${FAKE_BAD:-}" || "${buf}" != *"${FAKE_BAD}"* ]] || text="wrong"
  printf '%s\r\n%s' "${text}" "${prompt}" >&3
  buf=""
}
while read -r -N1 ch <&4; do
  buf+="${ch}"
  printf '%s' "${ch}" >>"${FAKE_DIR}/typed"
  case "${buf}" in
    *'echo reaped; fi'$'\r') reply "reaped" ;;
    *'BASH_VERSION'*$'\r') reply "5.3.0(1)-release" ;;
    *'EUID'*$'\r') reply "uid 0 0" ;;
    *'HISTFILE'*$'\r') reply "/system/current/commands/org.gnu.bash:/system/current/commands/net.landley.toybox|/virtual/runtime/machine/org.gnu.bash|vt100|/system/current/commands/org.gnu.bash/bash|" ;;
    *'type ls'$'\r') reply "ls is /system/current/commands/net.landley.toybox/ls" ;;
    *'ls /etc;'*$'\r') reply $'ls: /etc: No such file or directory\r\nstatus 1' ;;
    *'touch /system/current/probe'*$'\r') reply $'touch: /system/current/probe: Read-only file system\r\nstatus 1' ;;
    *'substituted)'$'\r') reply "substituted" ;;
    *'sleep 30'$'\r'$'\003') reply "^C" ;;
    *'echo "status $?"'$'\r') reply "status 130" ;;
    *'cho edited'$'\001'e$'\r') reply "edited" ;;
    *'echo recalled'$'\r') reply "recalled" ;;
    *$'\033[A\r') reply "recalled" ;;
    *$'\014')
      clear=$'\033[H\033[J'
      [[ -z "${FAKE_BAD:-}" || "${buf}" != *"${FAKE_BAD}"* ]] || clear=""
      printf '%s%s' "${clear}" "${prompt}" >&3
      buf=""
      ;;
    *'exit'$'\r')
      sleep "${FAKE_RESTART_DELAY:-0}"
      reply ""
      ;;
    *'ls -A /)'$'\r') reply "applications components library system users virtual volumes" ;;
    *'poweroff'$'\r')
      [ -z "${FAKE_PROMPT_FIRST:-}" ] || printf '%s' "${prompt}" >&3
      printf 'init: powering off\r\n' >&3
      [ -n "${FAKE_NO_POWEROFF:-}" ] || exit 0
      buf=""
      ;;
  esac
done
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

@test "the direct boot fails when QEMU does not exit on its own" {
  FAKE_DIRECT_HANGS=1 TIMEOUT=2 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  QEMU exits on its own"* ]]
}

@test "an init error stops the UEFI session at once" {
  printf 'init: error: cannot mount tmpfs\n' >>"${fake}/uefi.log"
  local start="${SECONDS}"

  TIMEOUT=30 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  ((SECONDS - start < 15))
  process_gone "${fake}/uefi.pid"
}

# Covers: console-shell R37
@test "a boot that never shows a prompt fails the prompt and every step without sending" {
  FAKE_NO_PROMPT=1 TIMEOUT=2 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  shell prompt"* ]]
  [[ "${output}" == *"  FAIL  bash 5.3 unpatched"* ]]
  [[ "${output}" == *"  FAIL  powers off"* ]]
  [[ "${output}" == *"SMOKE TEST FAILED" ]]
  [[ ! -e "${fake}/typed" ]]
  process_gone "${fake}/uefi.pid"
}

# Covers: console-shell R37
@test "every step of the session passes, in the order of the spec's table" {
  run scripts/smoke-test.sh

  [[ "${status}" -eq 0 ]]
  labels=("shell prompt" "bash 5.3 unpatched" "runs as uid 0" "environment"
    "ls from toybox" "no /etc" "edition read-only" "process substitution"
    "job control" "line editing" "history" "terminal description"
    "orphans reaped" "shell restarts" "root listing" "powers off")
  local previous=-1 position label
  for label in "${labels[@]}"; do
    [[ "${output}" == *"  PASS  ${label}"* ]]
    position="$(grep -n "  PASS  ${label}\$" <<<"${output}" | head -n 1 | cut -d: -f1)"
    ((position > previous))
    previous="${position}"
  done
}

# Covers: console-shell R37
@test "TIMEOUT bounds only the first prompt: the steps after it have their own limit" {
  TIMEOUT=2 run scripts/smoke-test.sh

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"  PASS  powers off"* ]]
}

# Covers: console-shell R37
@test "each step fails on a wrong reply, and the steps after it fail without sending" {
  # The label, the input the fake answers wrongly, and the first input that
  # only a later step sends.
  local rows=(
    "bash 5.3 unpatched|BASH_VERSION|EUID"
    "runs as uid 0|EUID|HISTFILE"
    "environment|HISTFILE|type ls"
    "ls from toybox|type ls|ls /etc"
    "no /etc|ls /etc|touch"
    "edition read-only|touch|substituted"
    "process substitution|substituted|sleep 30"
    "job control|status|cho edited"
    "line editing|cho edited|recalled"
    "terminal description|"$'\014'"|reaped"
    "orphans reaped|echo reaped; fi|exit"
    "root listing|ls -A /)|poweroff"
  )
  local row label bad later
  for row in "${rows[@]}"; do
    IFS='|' read -r label bad later <<<"${row}"
    rm -f "${fake}/typed"

    FAKE_BAD="${bad}" run scripts/smoke-test.sh

    [[ "${status}" -eq 1 ]]
    [[ "${output}" == *"  FAIL  ${label}"* ]]
    [[ "${output}" == *"  FAIL  powers off"* ]]
    [[ "$(cat "${fake}/typed")" != *"${later}"* ]]
    process_gone "${fake}/uefi.pid"
  done
}

# Covers: console-shell R37
@test "a wrong reply to the history step fails it" {
  FAKE_BAD=$'\033[A' run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  PASS  line editing"* ]]
  [[ "${output}" == *"  FAIL  history"* ]]
  [[ "${output}" == *"  FAIL  terminal description"* ]]
}

# Covers: console-shell R37, Q2
@test "a shell that restarts later than 5 seconds fails the restart step" {
  FAKE_RESTART_DELAY=7 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  PASS  orphans reaped"* ]]
  [[ "${output}" == *"  FAIL  shell restarts"* ]]
  [[ "${output}" == *"  FAIL  root listing"* ]]
}

# Covers: console-shell R37
@test "a poweroff that leaves QEMU running fails the step and QEMU is stopped" {
  FAKE_NO_POWEROFF=1 POWEROFF_TIMEOUT=2 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  powers off"* ]]
  [[ "${output}" == *"  PASS  root listing"* ]]
  process_gone "${fake}/uefi.pid"
}

# Covers: console-shell R37
@test "a prompt before init: powering off on its line still passes powers off" {
  FAKE_PROMPT_FIRST=1 run scripts/smoke-test.sh

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"  PASS  powers off"* ]]
}

# Covers: console-shell R37
@test "the step limit STEP_TIMEOUT is the wait for a step's prompt" {
  FAKE_DELAY=3 STEP_TIMEOUT=1 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  PASS  shell prompt"* ]]
  [[ "${output}" == *"  FAIL  bash 5.3 unpatched"* ]]
}

# Covers: console-shell R37
@test "the whole UEFI log is checked for a start failure and for no job control" {
  printf 'init: cannot start a shell on ttyS0: boom\n' >>"${fake}/uefi.log"
  printf 'bash: no job control in this shell\n' >>"${fake}/uefi.log"

  run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *'  FAIL  no "init: cannot start a shell"'* ]]
  [[ "${output}" == *'  FAIL  no "no job control"'* ]]
  [[ "${output}" == *'  PASS  no "init: error:"'* ]]
}

# Covers: console-shell R37
@test "the direct boot fails when a prompt appears in its log" {
  printf 'bash-5.3# \n' >>"${fake}/direct.log"

  run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  no shell"* ]]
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
