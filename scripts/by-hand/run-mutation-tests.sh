#!/usr/bin/env bash
#
# Task: mutation-tests every C test program, by hand
#
# Mutation-test every C test program, by hand: the audit's `c mutation tests`
# check run over the whole tree, with the same build reuse, pass records,
# minimum score, Mull timeout, result lines and trim. The audit runs only the
# programs the branch changed (mutation-scope R19, R20), so run this before
# merging a task the audit took up few programs for, or to check the whole
# tree.
#
# When:    by hand, to mutation-test every C test program as the audit does.
# How:     run (bash).
# Started: a person or agent.
#
# It runs `make vendor` first, which fetches only what the store lacks, since
# the check's steps need the vendor folders and nothing else of an earlier
# audit (R17). It prints as the audit does, at its lower priority, in a run of
# the checkout's instance that holds the audit's folders, and waits for any
# other run that holds them. `MUTATION_PROGRAMS` names the programs to mutate,
# space separated, as for the audit.
#
# Usage: scripts/by-hand/run-mutation-tests.sh
# Exit status: 0 when every check passed, 1 when one failed, 2 on an argument.
#
# Guides: languages/BASH

set -euo pipefail

# shellcheck source=scripts/on-audit/audit.bash
source "${BASH_SOURCE[0]%/*}/../on-audit/audit.bash"

readonly MUTATION_USAGE='usage: scripts/by-hand/run-mutation-tests.sh'

# The checks of the command: the vendor folders, then the C mutation check
# over every program.
mutation_checks() {
  check 'vendor' make vendor
  check 'c mutation tests' c_mutation_tests every_program
}

# Refuses any argument but the front's word for its body, then runs.
main() {
  if (($# > 0)) && [[ "$1" != --start-priority-body ]]; then
    printf '%s\n' "${MUTATION_USAGE}" >&2
    script_log_reason 'the arguments do not match the usage'
    script_fail 'it takes no arguments' 2
  fi
  audit_run mutation_checks "$@"
}

# Not run when a test sources this file to call its functions.
if [[ "${BASH_SOURCE[0]}" == "${0}" ]]; then
  # shellcheck source=scripts/lib/script-log.sh
  . "$(dirname -- "$0")/../lib/script-log.sh"
  script_log_start "$@"
  main "$@"
fi
