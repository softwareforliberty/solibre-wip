#!/bin/sh
#
# Print the folder of the gate's test programs in the build tree, relative to
# the checkout: the same in every checkout, the main one included, so that
# the coverage objects, which name their folder, can come from the compiler
# cache another checkout filled (gate-speed R10, two-instances R44).
# scripts/check and scripts/audit both name it from here.
#
# The suffix is what scripts/checkout-suffix.sh prints; the folder does not
# depend on it, and the argument stays so its callers need no change.
#
# Usage: gate-folder.sh <suffix>

set -eu

readonly USAGE='usage: gate-folder.sh <suffix>'

main() {
  if [ "$#" -ne 1 ]; then
    printf '%s\n' "${USAGE}" >&2
    exit 2
  fi
  printf 'build/obj/tests/gate\n'
}

main "$@"
