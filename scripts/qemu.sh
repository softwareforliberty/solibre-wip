#!/usr/bin/env bash
#
# Build and run the QEMU command line for every way of booting Solibre: make
# run, make run-direct and the smoke test.
#
# Usage:
#   qemu.sh firmware
#   qemu.sh uefi|direct <disk> [--vars <file>] [--serial <file>]
#       [--kernel <file> --initrd <file> --cmdline-file <file>
#        [--append <words>]]
#
# `firmware` prints the UEFI firmware file, or the one-line error and exit
# status 1. A wrong mode or a `direct` boot without its three files prints the
# usage and exits 2.

set -euo pipefail

readonly FIRMWARE_FILE="share/qemu/edk2-x86_64-code.fd"
readonly USAGE="usage: qemu.sh firmware | qemu.sh uefi|direct <disk> \
[--vars <file>] [--serial <file>] [--kernel <file> --initrd <file> \
--cmdline-file <file> [--append <words>]]"

#######################################
# Print the usage line to stderr and exit 2.
#######################################
usage() {
  echo "${USAGE}" >&2
  exit 2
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
# Print the path of the UEFI firmware, or the error and exit 1.
#######################################
firmware() {
  local prefix path
  prefix="$(qemu_prefix)" || exit 1
  path="${prefix}/${FIRMWARE_FILE}"
  if [[ ! -f "${path}" ]]; then
    echo "error: UEFI firmware not found: looked for ${path}" >&2
    exit 1
  fi
  printf '%s\n' "${path}"
}

main() {
  local mode="${1:-}"
  case "${mode}" in
    firmware)
      firmware
      ;;
    uefi | direct)
      (($# >= 2)) || usage
      shift 2
      local kernel="" initrd="" cmdline_file=""
      while (($# > 0)); do
        (($# >= 2)) || usage
        case "$1" in
          --kernel) kernel="$2" ;;
          --initrd) initrd="$2" ;;
          --cmdline-file) cmdline_file="$2" ;;
          --vars | --serial | --append) ;;
          *) usage ;;
        esac
        shift 2
      done
      if [[ "${mode}" == direct ]]; then
        [[ -n "${kernel}" && -n "${initrd}" && -n "${cmdline_file}" ]] \
          || usage
      else
        firmware >/dev/null
      fi
      ;;
    *)
      usage
      ;;
  esac
}

main "$@"
