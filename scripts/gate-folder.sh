#!/bin/sh
#
# Print the folder of the gate's test programs in the build objects volume,
# relative to the checkout: the same in every linked worktree, which has a
# volume of its own, so that the coverage objects, which name their folder,
# can come from the compiler cache another worktree filled (gate-speed R10);
# and carrying the id of the main checkout, whose volume clones may share
# (test-scaffolding R30). scripts/check and scripts/audit both name it from
# here.
#
# The suffix is what scripts/checkout-suffix.sh prints: empty for the main
# checkout.
#
# Usage: gate-folder.sh <suffix>

set -eu

readonly USAGE='usage: gate-folder.sh <suffix>'

main() {
  if [ "$#" -ne 1 ]; then
    printf '%s\n' "${USAGE}" >&2
    exit 2
  fi
  if [ -n "$1" ]; then
    printf 'build/obj/tests/gate\n'
  else
    printf 'build/obj/tests/gate-%s\n' "$(sh "${0%/*}/checkout-id.sh")"
  fi
}

main "$@"
