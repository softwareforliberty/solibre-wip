#!/bin/sh
#
# Task: prints the folder of the gate's test programs in the build tree
#
# Print the folder of the gate's test programs in the build tree, relative to
# the checkout: the same in every checkout, the main one included, so that
# the coverage objects, which name their folder, can come from the compiler
# cache another checkout filled (gate-speed R10, two-instances R44).
# scripts/check and scripts/audit both name it from here.
#
# When:    whenever a script below needs it; never run alone by a person.
# How:     run (sh), prints a path.
# Used by: the Makefile, scripts/check, scripts/audit.
#
# The suffix is what scripts/lib/checkout-suffix.sh prints; the folder does not
# depend on it, and the argument stays so its callers need no change.
#
# Usage: gate-test-folder.sh <suffix>

set -eu

readonly USAGE='usage: gate-test-folder.sh <suffix>'

main() {
  if [ "$#" -ne 1 ]; then
    printf '%s\n' "${USAGE}" >&2
    script_log_reason 'the arguments do not match the usage'
    exit 2
  fi
  printf 'build/obj/tests/gate\n'
}

# shellcheck source=scripts/lib/script-log.sh
. "$(dirname -- "$0")/script-log.sh"
script_log_start "$@"
main "$@"
