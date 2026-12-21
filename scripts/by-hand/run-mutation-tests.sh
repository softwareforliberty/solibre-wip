#!/usr/bin/env bash
#
# Task: mutation-tests the C test programs, only when the user asks
#
# Mutation-test the C test programs: the `c mutation tests` check, with its
# build reuse, pass records, minimum score, Mull timeout, result lines and
# trim, over every program, or with --changed over only those whose inputs
# the branch changed against master. It takes hours over the whole tree, so
# nothing runs it on its own: not the gate, check-all, the audit or a vibe
# (mutation-on-request R1, R3).
#
# When:    by hand, only when the user asks for mutation tests by name.
# How:     run (bash).
# Started: a person, or an agent the user asked.
#
# It runs `make vendor` first, which fetches only what the store lacks, since
# the check's steps need the vendor folders and nothing else of an earlier
# audit (R17). It prints as the audit does, at its lower priority, in a run of
# the checkout's instance that holds the audit's folders, and waits for any
# other run that holds them. `MUTATION_PROGRAMS` names the programs to mutate,
# space separated, as for the audit.
#
# Usage: scripts/by-hand/run-mutation-tests.sh [--changed]
# Exit status: 0 when every check passed, 1 when one failed, 2 on an argument.
#
# Guides: languages/BASH

set -euo pipefail

# shellcheck source=scripts/on-audit/audit.bash
source "${BASH_SOURCE[0]%/*}/../on-audit/audit.bash"

readonly MUTATION_USAGE='usage: scripts/by-hand/run-mutation-tests.sh [--changed]'

# The programs to mutate: every_program, or changed_programs for --changed.
MUTATION_SELECTOR=every_program

# The checks of the command: the vendor folders, then the C mutation check
# over the selector's programs.
mutation_checks() {
  check 'vendor' make vendor
  check 'c mutation tests' c_mutation_tests "${MUTATION_SELECTOR}"
}

# Refuses any argument but --changed, keeps the selector it names, then runs.
# The body gets the same arguments after the front's word, and the folder
# start_priority::launch adds last, which is never --changed.
main() {
  local arg
  if [[ "${1:-}" != --start-priority-body ]] \
    && { (($# > 1)) || [[ $# -eq 1 && "$1" != --changed ]]; }; then
    printf '%s\n' "${MUTATION_USAGE}" >&2
    script_log_reason 'the arguments do not match the usage'
    script_fail 'it takes only --changed' 2
  fi
  for arg in "$@"; do
    [[ "${arg}" != --changed ]] || MUTATION_SELECTOR=changed_programs
  done
  audit_run mutation_checks "$@"
}

# Not run when a test sources this file to call its functions.
if [[ "${BASH_SOURCE[0]}" == "${0}" ]]; then
  # shellcheck source=scripts/lib/script-log.sh
  . "$(dirname -- "$0")/../lib/script-log.sh"
  script_log_start "$@"
  main "$@"
fi
