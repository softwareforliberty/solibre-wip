#!/bin/sh
#
# Check that every setting in a kernel config fragment is in the merged
# config, so a setting that didn't take fails the build.
#
# When:    during make's kernel build, after the config is merged.
# How:     run (sh) in the dev container.
# Started: the Makefile's kernel goal.
#
# Usage: kernel-check-config-fragment.sh <fragment> <config>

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
