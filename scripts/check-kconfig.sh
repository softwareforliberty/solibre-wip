#!/bin/sh
#
# Check that every setting in a kernel config fragment is in the merged
# config, so a setting that didn't take fails the build.
#
# Usage: check-kconfig.sh <fragment> <config>

set -eu

main() {
  while IFS= read -r line; do
    case "${line}" in
      CONFIG_* | "# CONFIG_"*) ;;
      *) continue ;;
    esac
    if ! grep -qxF -- "${line}" "$2"; then
      echo "check-kconfig: '${line}' from $1 is not in $2" >&2
      exit 1
    fi
  done <"$1"
}

main "$@"
