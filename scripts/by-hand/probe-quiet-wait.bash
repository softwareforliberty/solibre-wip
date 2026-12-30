#!/usr/bin/env bash
#
# Task: runs the audit's quiet wait alone and prints the wait line it writes
#
# Runs the audit's quiet_wait for one program name, in the checkout's
# instance, and prints the wait line it appended to the results and how long
# the wait took. It shows the two outcomes steadier-speed-checks R2 asks to be
# recorded: on a quiet engine the wait ends after the first two samples, about
# 4 s; with a CPU-bound process on every processor it ends after
# QUIET_WAIT_SECONDS with the timed-out line.
#
# When:    by hand, to check or measure the quiet wait; never in the gate.
# How:     run (bash).
# Started: a person or agent.
#
# Usage: [QUIET_WAIT_SECONDS=<n>] scripts/by-hand/probe-quiet-wait.bash [<program>]
#
# <program> is the name in the wait line, text-area-speed when not given.
#
# Guides: languages/BASH

set -euo pipefail

# shellcheck source=/dev/null # The audit's functions, checked with it.
source "$(dirname -- "${BASH_SOURCE[0]}")/../on-audit/audit.bash"

main() {
  local started="${SECONDS}"
  cd -- "$(git rev-parse --show-toplevel)"
  start_run command
  # shellcheck disable=SC2154 # start_run sets it.
  quiet_wait "${1:-text-area-speed}"
  cat -- "${RESULTS}"
  printf 'the wait ran %d s in all\n' "$((SECONDS - started))"
}

# Runs only when executed, so the tests can source the functions.
if [[ "${BASH_SOURCE[0]}" == "$0" ]]; then
  # shellcheck source=scripts/lib/script-log.sh
  . "$(dirname -- "$0")/../lib/script-log.sh"
  script_log_start "$@"
  main "$@"
fi
