#!/bin/sh
#
# Task: installs a file only when its content differs, keeping make's times
#
# Install <src> as <dst> only when the content differs, so make sees an
# unchanged file as unchanged.
#
# When:    during make, in any recipe that writes a file only when its content
#          changes.
# How:     run (sh).
# Started: Makefile recipes (INSTALL_TO, the kernel's bzImage).
#
# Usage: any-install-if-changed.sh <src> <dst>

set -eu

HERE=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
readonly HERE

# shellcheck source=scripts/lib/remove-what-a-run-made.sh
. "${HERE}/../lib/remove-what-a-run-made.sh"

main() {
  if [ -f "$2" ] && cmp -s "$1" "$2"; then
    script_skip "$2 already holds this content, so its time stays"
  fi
  # The copy goes through a temporary file, which every exit removes.
  # shellcheck disable=SC2119 # No suffix: no containers here.
  cleanup_init
  cleanup_path "$2.tmp"
  cp "$1" "$2.tmp"
  mv "$2.tmp" "$2"
}

# shellcheck source=scripts/lib/script-log.sh
. "$(dirname -- "$0")/../lib/script-log.sh"
script_log_start "$@"
main "$@"
