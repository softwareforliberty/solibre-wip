#!/bin/sh
#
# Install <src> as <dst> only when the content differs, so make sees an
# unchanged file as unchanged.
#
# Usage: install-if-changed.sh <src> <dst>

set -eu

HERE=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
readonly HERE

# shellcheck source=scripts/lib/remove-what-a-run-made.sh
. "${HERE}/lib/remove-what-a-run-made.sh"

main() {
  if [ -f "$2" ] && cmp -s "$1" "$2"; then
    return 0
  fi
  # The copy goes through a temporary file, which every exit removes.
  # shellcheck disable=SC2119 # No suffix: no containers here.
  cleanup_init
  cleanup_path "$2.tmp"
  cp "$1" "$2.tmp"
  mv "$2.tmp" "$2"
}

main "$@"
