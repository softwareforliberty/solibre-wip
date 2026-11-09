#!/bin/sh
#
# Install <src> as <dst> only when the content differs, so make sees an
# unchanged file as unchanged.
#
# Usage: install-if-changed.sh <src> <dst>

set -eu

main() {
  if [ -f "$2" ] && cmp -s "$1" "$2"; then
    return 0
  fi
  # The copy goes through a temporary file, which a failure removes.
  if ! cp "$1" "$2.tmp" || ! mv "$2.tmp" "$2"; then
    rm -f "$2.tmp"
    return 1
  fi
}

main "$@"
