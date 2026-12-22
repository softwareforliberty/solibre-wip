#!/usr/bin/env bash
#
# Task: builds the QEMU command line and boots Solibre
#
# Build and run the QEMU command line for every way of booting Solibre: make
# run, make run-direct and the smoke test.
#
# When:    during make run and make run-direct, and the audit's boot smoke
#          test.
# How:     run on the Mac (QEMU runs natively).
# Started: the Makefile's run goals, scripts/on-audit/boot-smoke-test-qemu.sh.
#
# Usage:
#   run-boot-qemu.sh firmware
#   run-boot-qemu.sh uefi|direct <disk> [--vars <file>] [--serial <file>]
#       [--serial-pipe <base>] [--screen <width>x<height>] [--qmp <base>]
#       [--title <text>] [--kernel <file> --initrd <file> --cmdline-file <file>
#        [--append <words>]]
#
# `firmware` prints the UEFI firmware code file, or the one-line error and
# exit status 1. A missing variable store is copied from Homebrew QEMU's
# template, or, from QEMU 11.2 on, which no longer ships it, from the copy of
# QEMU 11.1's kept in firmware/ next to this script. A wrong mode or a `direct` boot without its three files prints the
# usage and exits 2. The other modes `exec` QEMU, with a window and the serial
# port on the terminal, or headless with the serial port in a file when
# --serial is given, or with the serial port on two FIFOs the caller made,
# <base>.in to write to the guest and <base>.out to read from it, when
# --serial-pipe is given. Every boot has a USB tablet on an xHCI controller.
# --screen adds virtio-gpu at that size with no window, and --qmp a QMP monitor
# on the FIFOs <base>.in and <base>.out, both with --serial-pipe. --title names
# the QEMU process and its window (-name <text>).

set -euo pipefail

if ((BASH_VERSINFO[0] < 4 || (BASH_VERSINFO[0] == 4 && BASH_VERSINFO[1] < 4))); then
  echo "error: Bash 4.4 or later is required (brew install bash)" >&2
  exit 1
fi

readonly FIRMWARE_FILE="share/qemu/edk2-x86_64-code.fd"
readonly VARS_TEMPLATE="share/qemu/edk2-i386-vars.fd"
# QEMU 11.1's pc-bios/edk2-i386-vars.fd.bz2, SHA-256
# 83470f393b9a200838b2292a65ca5708a109005d65a6422f3fa23cb21c8179b9.
KEPT_TEMPLATE="$(dirname -- "$0")/firmware/edk2-i386-vars.fd.bz2"
readonly KEPT_TEMPLATE
readonly USAGE="usage: run-boot-qemu.sh firmware | run-boot-qemu.sh uefi|direct <disk> \
[--vars <file>] [--serial <file>] [--serial-pipe <base>] \
[--screen <width>x<height>] [--qmp <base>] [--title <text>] \
[--kernel <file> --initrd <file> --cmdline-file <file> [--append <words>]]"

#######################################
# Print the usage line to stderr and exit 2.
#######################################
usage() {
  echo "${USAGE}" >&2
  script_log_reason 'the arguments do not match the usage'
  exit 2
}

#######################################
# Print the argument with each comma doubled, as QEMU reads a literal comma
# in an option's value.
# Arguments:
#   The text to escape.
#######################################
qemu_escape() {
  printf '%s\n' "${1//,/,,}"
}

#######################################
# Print the Homebrew QEMU prefix, or the UEFI firmware error and exit 1.
#######################################
qemu_prefix() {
  local prefix
  if ! prefix="$(brew --prefix qemu 2>/dev/null)"; then
    echo "error: UEFI firmware not found: 'brew --prefix qemu' failed" >&2
    exit 1
  fi
  printf '%s\n' "${prefix}"
}

#######################################
# Print the path of the UEFI firmware code file, or the error and exit 1.
#######################################
firmware() {
  local path
  path="$(qemu_prefix)/${FIRMWARE_FILE}" || exit 1
  if [[ ! -f "${path}" ]]; then
    echo "error: UEFI firmware not found: looked for ${path}" >&2
    exit 1
  fi
  printf '%s\n' "${path}"
}

#######################################
# Write a fresh variable store: a copy of Homebrew QEMU's template, or, when
# it ships none (QEMU 11.2 on), of the kept one. Exits 1 when neither works.
# Arguments:
#   Path of the variable store.
#######################################
new_vars() {
  local vars="$1" template
  template="$(qemu_prefix)/${VARS_TEMPLATE}" || exit 1
  mkdir -p -- "$(dirname -- "${vars}")" || exit 1
  if [[ -f "${template}" ]]; then
    cp -- "${template}" "${vars}" && return 0
  elif bunzip2 -c -- "${KEPT_TEMPLATE}" >"${vars}"; then
    return 0
  fi
  rm -f -- "${vars}"
  echo "error: cannot write the UEFI variable store ${vars}" >&2
  exit 1
}

#######################################
# Print the QEMU arguments the UEFI boot adds: the read-only firmware code
# and the writable variable store, which is made from a template when it is
# missing.
# Arguments:
#   Path of the variable store.
#######################################
uefi_args() {
  local vars="$1" code
  code="$(firmware)" || exit 1
  if [[ ! -f "${vars}" ]]; then
    new_vars "${vars}"
  fi
  printf '%s\n' \
    -drive "if=pflash,format=raw,unit=0,readonly=on,file=$(qemu_escape "${code}")" \
    -drive "if=pflash,format=raw,unit=1,file=$(qemu_escape "${vars}")"
}

#######################################
# Print the QEMU arguments the direct boot adds: the kernel, the initramfs
# and the command line from its file, without the newline, then the extra
# words if there are any.
# Arguments:
#   Kernel, initramfs, command line file and extra words.
#######################################
direct_args() {
  local cmdline
  cmdline="$(tr -d '\n' <"$3")"
  printf '%s\n' -kernel "$1" -initrd "$2" \
    -append "${cmdline}${4:+ $4}"
}

#######################################
# Print the QEMU arguments for the display and the serial port: a window with
# serial on the terminal, or headless with serial in the given file or on the
# FIFOs <base>.in and <base>.out. The window hides the host pointer while it is
# over it (display-core R40), since the scene draws its own cursor. The serial
# port is `mon:stdio`, so Ctrl-C reaches the guest and Ctrl-A then X quits QEMU
# (console-shell R36).
# Globals:
#   QEMU_RES
# Arguments:
#   Path of the serial file, or empty; the FIFO base, or empty; the screen
#   size for the FIFO boot, or empty.
#######################################
console_args() {
  local resolution="${QEMU_RES:-2560x1600}"
  if [[ -n "$1" ]]; then
    printf '%s\n' -display none -serial "file:$1" -monitor none
  elif [[ -n "$2" ]]; then
    printf '%s\n' -serial "pipe:$2" -monitor none
    if [[ -n "$3" ]]; then
      printf '%s\n' -vga none -display none \
        -device "virtio-gpu-pci,id=gpu0,xres=${3%x*},yres=${3#*x}"
    else
      printf '%s\n' -display none
    fi
  else
    printf '%s\n' -vga none \
      -device "virtio-gpu-pci,xres=${resolution%x*},yres=${resolution#*x}" \
      -display cocoa,show-cursor=off -serial mon:stdio
  fi
}

#######################################
# Exec QEMU for a boot mode.
# Arguments:
#   The mode, the disk, then the options.
#######################################
boot() {
  local mode="$1" disk="$2" vars="" serial="" pipe="" kernel="" initrd=""
  local cmdline_file="" append="" screen="" qmp="" title=""
  shift 2
  while (($# > 0)); do
    (($# >= 2)) || usage
    case "$1" in
      --vars) vars="$2" ;;
      --serial) serial="$2" ;;
      --serial-pipe) pipe="$2" ;;
      --kernel) kernel="$2" ;;
      --initrd) initrd="$2" ;;
      --cmdline-file) cmdline_file="$2" ;;
      --append) append="$2" ;;
      --screen) screen="$2" ;;
      --qmp) qmp="$2" ;;
      --title) title="$2" ;;
      *) usage ;;
    esac
    shift 2
  done

  local extra
  local -a args=(
    -machine q35 -cpu max -smp 2 -m 2G -no-reboot
    -drive "file=$(qemu_escape "${disk}"),if=none,id=disk,format=raw"
    -device "virtio-blk-pci,drive=disk"
  )
  if [[ "${mode}" == uefi ]]; then
    [[ -n "${vars}" ]] || usage
    extra="$(uefi_args "${vars}")" \
      || script_fail 'the UEFI firmware could not be set up: see the error above'
  else
    [[ -n "${kernel}" && -n "${initrd}" && -n "${cmdline_file}" ]] \
      || usage
    extra="$(direct_args "${kernel}" "${initrd}" "${cmdline_file}" \
      "${append}")"
  fi
  mapfile -t -O "${#args[@]}" args <<<"${extra}"
  mapfile -t -O "${#args[@]}" args < <(console_args "${serial}" "${pipe}" "${screen}")
  args+=(-device qemu-xhci -device usb-tablet)
  if [[ -n "${title}" ]]; then
    args+=(-name "guest=$(qemu_escape "${title}")")
  fi
  if [[ -n "${qmp}" ]]; then
    args+=(-chardev "pipe,id=qmp,path=${qmp}" -mon "chardev=qmp,mode=control")
  fi
  exec qemu-system-x86_64 "${args[@]}"
}

main() {
  case "${1:-}" in
    firmware) firmware ;;
    uefi | direct)
      (($# >= 2)) || usage
      boot "$@"
      ;;
    *) usage ;;
  esac
}

# shellcheck source=scripts/lib/script-log.sh
. "$(dirname -- "$0")/../lib/script-log.sh"
script_log_start "$@"
main "$@"
